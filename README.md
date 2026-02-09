# btc-cw-core

A high-performance, dependency-light C++17 static library that prepares Bitcoin transactions for **Morse Code (CW) transmission** over radio frequencies.

The library takes a raw, signed Bitcoin transaction in hex and produces a `std::vector<int8_t>` timing array that a Physical Layer (radio keyer, SDR, or microcontroller) can execute directly.

## Table of Contents

- [Overview](#overview)
- [Architecture](#architecture)
- [Protocol Frame Format](#protocol-frame-format)
- [Modules](#modules)
  - [Base43 Encoding](#base43-encoding)
  - [Integrity Layer (CRC-32)](#integrity-layer-crc-32)
  - [Morse Engine](#morse-engine)
  - [Transaction Validator](#transaction-validator)
- [Building](#building)
- [Usage](#usage)
  - [Quick Start](#quick-start)
  - [Step-by-Step Pipeline](#step-by-step-pipeline)
  - [Morse Output Interpretation](#morse-output-interpretation)
- [API Reference](#api-reference)
- [Testing](#testing)
- [Design Decisions](#design-decisions)
- [Project Structure](#project-structure)
- [License](#license)

## Overview

Bitcoin transactions are typically 200-400 bytes of binary data. Transmitting them over CW (Morse code) requires:

1. **Compact encoding** -- reduce the byte stream to a character set that is efficient in Morse.
2. **Error detection** -- add a checksum so the receiver can verify integrity.
3. **Protocol framing** -- wrap the payload so the receiver knows where it starts and ends.
4. **Morse generation** -- convert the framed string into a keying sequence.

btc-cw-core handles all four steps as a composable pipeline of static methods, entirely in-process with no heap-heavy allocations.

## Architecture

```
                   Raw Signed TX (hex)
                          |
                   [Transaction::validate]
                          |
                   [Transaction::hex_to_bytes]
                          |
                   [Base43::encode]
                          |
                   [Checksum::frame]
                          |
              "KKK <PAYLOAD><CRC32> AR"
                          |
                   [MorseEncoder::encode]
                          |
              std::vector<int8_t>  (+1 = ON, -1 = OFF)
                          |
                   Physical Layer (radio keyer)
```

## Protocol Frame Format

Every transmission follows this structure:

```
KKK <PAYLOAD><CRC32> AR
```

| Field | Description |
|-------|-------------|
| `KKK` | Preamble -- three repetitions of `K` (`-.-`) to allow the receiver to synchronise timing and AGC. Followed by a word gap (space). |
| `PAYLOAD` | The Base43-encoded transaction bytes. |
| `CRC32` | A 4-character Base43-encoded CRC-32 (IEEE 802.3) checksum computed over the `PAYLOAD` string. |
| `AR` | End-of-message prosign (`.-.-. `) indicating transmission complete. Preceded by a word gap. |

## Modules

### Base43 Encoding

**Header:** `include/btccw/base43.hpp`
**Source:** `src/base43.cpp`

Maps arbitrary byte sequences into a 43-character alphabet optimised for short Morse code representations:

```
0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +/.:-?
```

**Why 43?** Each character was chosen to have a short or commonly-used Morse pattern. The `+` character maps to the prosign AR (`.-.-.`), a natural fit for radio protocols. Digits and uppercase letters cover the bulk of encodings; the six punctuation characters (`+`, `/`, `.`, `:`, `-`, `?`) fill out the base while keeping average Morse length low.

**Algorithm:** BigInt-style repeated division. The input byte array is treated as a big-endian unsigned integer and divided by 43 until the quotient reaches zero. Leading zero bytes are preserved as leading `0` characters (analogous to Base58 in Bitcoin). This correctly handles variable-length inputs including full ~250-byte transactions.

**Expansion ratio:** ~1.48x (a 250-byte transaction encodes to ~370 Base43 characters).

### Integrity Layer (CRC-32)

**Header:** `include/btccw/checksum.hpp`
**Source:** `src/checksum.cpp`

Provides error detection for the over-the-air payload.

- **Algorithm:** CRC-32 with the IEEE 802.3 polynomial (`0xEDB88320` reflected).
- **Implementation:** `constexpr` 256-entry lookup table, computed at compile time.
- **Checksum field:** The 32-bit CRC is serialized as 4 big-endian bytes, then Base43-encoded and padded/truncated to exactly 4 characters. This fixed width simplifies receiver parsing.
- **Frame assembly:** `Checksum::frame()` computes the CRC over the payload string, appends the encoded checksum, and wraps everything in the `KKK ... AR` protocol envelope.

### Morse Engine

**Header:** `include/btccw/morse.hpp`
**Source:** `src/morse.cpp`

Converts a string into a timing array following ITU Morse code timing:

| Element | Duration (units) |
|---------|-----------------|
| Dot (dit) | 1 |
| Dash (dah) | 3 |
| Intra-character gap | 1 (between elements of the same character) |
| Inter-character gap | 3 (between characters) |
| Word gap | 7 (between words, triggered by space) |

**Output format:** `std::vector<int8_t>` where each element is one timing unit:
- `+1` = signal ON (key down / carrier present)
- `-1` = signal OFF (key up / no carrier)

To produce an actual waveform, multiply the unit count by your desired unit duration. At 20 WPM, one unit is approximately 60 ms.

**Character coverage:** All 43 Base43 characters are mapped:
- `A`-`Z` (26 letters)
- `0`-`9` (10 digits)
- `+` `.-.-.` (prosign AR)
- `/` `-..-.`
- `.` `.-.-.-`
- `:` `---...`
- `-` `-....-`
- `?` `..--..`
- Space triggers a 7-unit word gap.

### Transaction Validator

**Header:** `include/btccw/transaction.hpp`
**Source:** `src/transaction.cpp`

Validates that a hex string is a plausibly signed Bitcoin transaction before encoding.

**Structural parsing:**
- Reads version, input count, inputs (prev txid + vout + scriptSig + sequence), output count, outputs (value + scriptPubKey), and locktime.
- Detects and handles **segregated witness** (segwit) transactions (marker `0x00`, flag `0x01`).
- Extracts DER-encoded ECDSA signatures and compressed/uncompressed public keys from:
  - **Legacy inputs:** P2PKH-style scriptSig (`<sig> <pubkey>`).
  - **Segwit inputs:** Witness stack items (item 0 = signature, item 1 = pubkey).

**Cryptographic validation:**
- Uses **libsecp256k1** (`secp256k1_ecdsa_signature_parse_der` and `secp256k1_ec_pubkey_parse`) to verify that extracted signatures and public keys are valid curve objects.
- Full signature verification (against a sighash) is intentionally not performed, as that would require the UTXO set. Successful DER + pubkey parsing is sufficient to confirm the blob is a genuine signed transaction rather than random data.

**Hex utilities:**
- `hex_to_bytes()` / `bytes_to_hex()` -- zero-allocation-friendly hex conversion with strict input validation (rejects odd-length strings and non-hex characters).

## Building

### Prerequisites

- C++17 compiler (GCC 8+, Clang 7+, MSVC 2017+)
- CMake 3.15+
- Git (for submodules)

### Clone and Build

```bash
git clone --recursive https://github.com/user/btc-cw-core.git
cd btc-cw-core

# If you forgot --recursive:
git submodule update --init --recursive

# Configure and build
cmake -S . -B build -DBTCCW_BUILD_TESTS=ON
cmake --build build -j$(nproc)
```

### Build Options

| Option | Default | Description |
|--------|---------|-------------|
| `BTCCW_BUILD_TESTS` | `OFF` | Build the unit test executable |

### Linking in Your Project

As a CMake subdirectory:

```cmake
add_subdirectory(path/to/btc-cw-core)
target_link_libraries(your_target PRIVATE btccw_core)
```

The library exports its `include/` directory as a `PUBLIC` include path, so downstream targets automatically get access to all headers.

## Usage

### Quick Start

```cpp
#include <btccw/btccw.hpp>  // umbrella header
#include <iostream>

int main() {
    // 1. Your raw signed transaction hex
    std::string raw_hex = "0100000001...";  // full hex string

    // 2. Validate it
    if (!btccw::Transaction::validate(raw_hex)) {
        std::cerr << "Invalid transaction\n";
        return 1;
    }

    // 3. Convert hex to bytes, then Base43-encode
    auto bytes = btccw::Transaction::hex_to_bytes(raw_hex);
    std::string payload = btccw::Base43::encode(bytes);

    // 4. Wrap in protocol frame (adds preamble, CRC, end-of-message)
    std::string frame = btccw::Checksum::frame(payload);

    // 5. Generate Morse timing array
    auto timing = btccw::MorseEncoder::encode(frame);

    // 6. Feed to your Physical Layer
    //    Each element is +1 (key ON) or -1 (key OFF), one per timing unit.
    //    At 20 WPM, one unit = ~60ms.
    for (int8_t t : timing) {
        if (t > 0) key_on();
        else       key_off();
        delay(60);  // milliseconds per unit
    }
}
```

### Step-by-Step Pipeline

```cpp
#include <btccw/base43.hpp>
#include <btccw/checksum.hpp>
#include <btccw/morse.hpp>
#include <btccw/transaction.hpp>

// --- Step 1: Validate ---
bool ok = btccw::Transaction::validate(hex);
// Returns true if the hex parses as a valid signed transaction.

// --- Step 2: Encode ---
auto raw = btccw::Transaction::hex_to_bytes(hex);
std::string b43 = btccw::Base43::encode(raw);
// e.g. "3R7HY0VKQZ..."

// --- Step 3: Frame ---
std::string framed = btccw::Checksum::frame(b43);
// e.g. "KKK 3R7HY0VKQZ...A8B2 AR"
//       ^^^                ^^^^ ^^
//       preamble           CRC  end-of-message

// --- Step 4: To Morse ---
auto morse = btccw::MorseEncoder::encode(framed);
// std::vector<int8_t> of +1/-1 timing units.
```

### Morse Output Interpretation

The timing array is hardware-agnostic. Here are common ways to consume it:

**Direct GPIO keying (embedded):**
```cpp
for (int8_t unit : timing) {
    gpio_write(TX_PIN, unit > 0 ? HIGH : LOW);
    delay_us(unit_duration_us);
}
```

**Audio tone generation (SDR / sound card):**
```cpp
for (int8_t unit : timing) {
    if (unit > 0)
        output_sine(frequency_hz, unit_duration);
    else
        output_silence(unit_duration);
}
```

**Waveform visualisation:**
```
+1 __|^^|___|^^|^^|^^|___...   (dot, gap, dash, gap, ...)
-1
```

### Choosing WPM (Words Per Minute)

The unit duration determines transmission speed:

| WPM | Unit Duration |
|-----|--------------|
| 5   | 240 ms |
| 10  | 120 ms |
| 15  | 80 ms |
| 20  | 60 ms |
| 25  | 48 ms |

Formula: `unit_ms = 1200 / WPM`

A typical 250-byte transaction at 20 WPM takes approximately 8-12 minutes to transmit.

## API Reference

### `btccw::Base43`

| Method | Signature | Description |
|--------|-----------|-------------|
| `encode` | `static std::string encode(const uint8_t* data, std::size_t len)` | Encode raw bytes to Base43 string |
| `encode` | `static std::string encode(const std::vector<uint8_t>& data)` | Convenience overload |
| `decode` | `static std::vector<uint8_t> decode(std::string_view encoded)` | Decode Base43 string to bytes; returns empty on error |

**Constants:** `kCharset` (43-char alphabet), `kBase` (43)

### `btccw::Checksum`

| Method | Signature | Description |
|--------|-----------|-------------|
| `crc32` | `static uint32_t crc32(const uint8_t* data, std::size_t len) noexcept` | Compute CRC-32 over raw bytes |
| `crc32` | `static uint32_t crc32(std::string_view data) noexcept` | Compute CRC-32 over a string |
| `encode_crc` | `static std::string encode_crc(uint32_t crc)` | Encode CRC as 4-char Base43 string |
| `frame` | `static std::string frame(std::string_view payload)` | Build complete protocol frame |

### `btccw::MorseEncoder`

| Method | Signature | Description |
|--------|-----------|-------------|
| `encode` | `static std::vector<int8_t> encode(std::string_view text)` | Convert string to Morse timing array |
| `lookup` | `static const char* lookup(char c) noexcept` | Get dot/dash pattern for a character; returns `nullptr` if unmapped |

**Constants:** `kDot` (1), `kDash` (3), `kIntraCharGap` (1), `kInterCharGap` (3), `kWordGap` (7)

### `btccw::Transaction`

| Method | Signature | Description |
|--------|-----------|-------------|
| `validate` | `static bool validate(std::string_view raw_hex)` | Validate a hex-encoded signed Bitcoin transaction |
| `hex_to_bytes` | `static std::vector<uint8_t> hex_to_bytes(std::string_view hex)` | Hex to bytes; returns empty on error |
| `bytes_to_hex` | `static std::string bytes_to_hex(const uint8_t* data, std::size_t len)` | Bytes to lowercase hex string |

## Testing

```bash
# Build with tests
cmake -S . -B build -DBTCCW_BUILD_TESTS=ON
cmake --build build

# Run
./build/btccw_tests

# Or via CTest
cd build && ctest --output-on-failure
```

The test suite covers:
- **Base43:** Round-trip encode/decode, leading zeros, charset validation, invalid input rejection.
- **Checksum:** CRC-32 against known IEEE test vector (`"123456789"` -> `0xCBF43926`), empty input, frame structure validation.
- **Morse:** Individual dot/dash, letter patterns, inter-character gaps, word gaps, lookup coverage for all Base43 characters.
- **Transaction:** Hex round-trip, odd-length rejection, non-hex rejection, empty/garbage input rejection.

## Design Decisions

**Base43 over Base64/Base58:**
Base64 includes characters like `=`, `\`, and lowercase letters that either have no Morse representation or are indistinguishable from uppercase in CW. Base58 is better but still uses lowercase. Base43 uses only characters with distinct, relatively short Morse patterns.

**CRC-32 over SHA-256:**
CRC-32 is sufficient for error detection on a noisy radio channel. SHA-256 would provide collision resistance (unnecessary here) at the cost of a 32-byte checksum instead of 4 bytes. Over Morse, those extra bytes would add significant air time.

**`std::vector<int8_t>` timing output:**
A signed byte per timing unit is the simplest possible representation. It avoids coupling the library to any specific hardware timer, GPIO, or audio API. The Physical Layer is free to interpret it however it needs.

**Structural validation only (no sighash):**
Full ECDSA verification would require the UTXO set to compute the sighash. Since btc-cw-core operates offline with only the raw transaction, it validates structure + DER/pubkey parsing via libsecp256k1 as a strong heuristic.

**Static methods, no instances:**
All module classes use static methods. There is no mutable state, making the library thread-safe by design.

## Project Structure

```
btc-cw-core/
├── CMakeLists.txt                  # Build system
├── .gitignore
├── README.md
├── extern/
│   └── secp256k1/                  # bitcoin-core/secp256k1 (git submodule)
├── include/btccw/
│   ├── btccw.hpp                   # Umbrella header
│   ├── base43.hpp                  # Base43 codec
│   ├── checksum.hpp                # CRC-32 + protocol framing
│   ├── morse.hpp                   # Morse timing engine
│   └── transaction.hpp             # TX validation
├── src/
│   ├── base43.cpp
│   ├── checksum.cpp
│   ├── morse.cpp
│   └── transaction.cpp
└── tests/
    └── test_main.cpp               # Unit tests (no external framework)
```

## License

This project is provided as-is. See individual source files for details. libsecp256k1 is subject to its own [MIT license](extern/secp256k1/COPYING).
