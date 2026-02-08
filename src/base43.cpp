#include "btccw/base43.hpp"

#include <algorithm>
#include <cstring>

namespace btccw {

// ---------------------------------------------------------------------------
// BigInt-style base conversion
//
// We treat the input byte array as a big-endian unsigned integer and
// repeatedly divide by 43, collecting remainders.  This is the canonical
// base-conversion algorithm; it handles arbitrary lengths correctly.
//
// Leading zero bytes are preserved as leading '0' characters (analogous to
// Base58's treatment of leading 0x00 bytes).
// ---------------------------------------------------------------------------

std::string Base43::encode(const uint8_t* data, std::size_t len) {
    if (len == 0) return {};

    // Count leading zero bytes – each maps to a leading '0' in output.
    std::size_t leading_zeros = 0;
    while (leading_zeros < len && data[leading_zeros] == 0) {
        ++leading_zeros;
    }

    // Work on a mutable copy for the repeated-division algorithm.
    std::vector<uint8_t> num(data, data + len);

    // Worst-case output length: ceil(len * 8 / log2(43)) ≈ len * 1.48
    std::string result;
    result.reserve(static_cast<std::size_t>(len * 1.5) + 2);

    while (!num.empty()) {
        uint32_t remainder = 0;
        std::vector<uint8_t> quotient;
        quotient.reserve(num.size());

        for (auto byte : num) {
            uint32_t acc = (remainder << 8) | byte;
            uint32_t q   = acc / kBase;
            remainder     = acc % kBase;
            if (!quotient.empty() || q != 0) {
                quotient.push_back(static_cast<uint8_t>(q));
            }
        }

        result.push_back(kCharset[remainder]);
        num = std::move(quotient);
    }

    // Add leading zeros.
    for (std::size_t i = 0; i < leading_zeros; ++i) {
        result.push_back(kCharset[0]);
    }

    // The digits were collected least-significant first; reverse.
    std::reverse(result.begin(), result.end());
    return result;
}

std::string Base43::encode(const std::vector<uint8_t>& data) {
    return encode(data.data(), data.size());
}

// ---------------------------------------------------------------------------
// Decode
// ---------------------------------------------------------------------------

int Base43::char_to_val(char c) noexcept {
    // Linear scan over 43 characters is tiny; keep it branchless.
    for (int i = 0; i < static_cast<int>(kBase); ++i) {
        if (kCharset[i] == c) return i;
    }
    return -1;
}

std::vector<uint8_t> Base43::decode(std::string_view encoded) {
    if (encoded.empty()) return {};

    // Count leading '0' (charset[0]) characters.
    std::size_t leading_zeros = 0;
    while (leading_zeros < encoded.size() && encoded[leading_zeros] == kCharset[0]) {
        ++leading_zeros;
    }

    // Convert from base-43 digits to a big integer in base-256.
    // Start with a vector of base-43 digit values.
    std::vector<uint32_t> digits;
    digits.reserve(encoded.size());
    for (char c : encoded) {
        int v = char_to_val(c);
        if (v < 0) return {};  // invalid character
        digits.push_back(static_cast<uint32_t>(v));
    }

    // Allocate enough space for the result.
    std::vector<uint8_t> result;
    result.reserve(encoded.size());

    while (!digits.empty()) {
        uint32_t remainder = 0;
        std::vector<uint32_t> quotient;
        quotient.reserve(digits.size());

        for (auto d : digits) {
            uint32_t acc = remainder * kBase + d;
            uint32_t q   = acc / 256;
            remainder     = acc % 256;
            if (!quotient.empty() || q != 0) {
                quotient.push_back(q);
            }
        }

        result.push_back(static_cast<uint8_t>(remainder));
        digits = std::move(quotient);
    }

    // Add leading zero bytes.
    for (std::size_t i = 0; i < leading_zeros; ++i) {
        result.push_back(0);
    }

    // Collected least-significant first; reverse.
    std::reverse(result.begin(), result.end());
    return result;
}

} // namespace btccw
