#include "btccw/base43.hpp"
#include "btccw/checksum.hpp"
#include "btccw/morse.hpp"
#include "btccw/transaction.hpp"

#include <cassert>
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

// ---------------------------------------------------------------------------
// Minimal test harness (no external test framework required)
// ---------------------------------------------------------------------------

static int g_pass = 0;
static int g_fail = 0;

#define TEST(name) static void name()
#define RUN(name)                                                         \
    do {                                                                  \
        std::printf("  %-40s", #name);                                    \
        try { name(); std::printf("PASS\n"); ++g_pass; }                  \
        catch (...) { std::printf("FAIL\n"); ++g_fail; }                  \
    } while (0)

#define ASSERT_EQ(a, b)   do { if (!((a) == (b))) throw 1; } while (0)
#define ASSERT_TRUE(expr)  do { if (!(expr))      throw 1; } while (0)
#define ASSERT_FALSE(expr) do { if ((expr))       throw 1; } while (0)

// ===========================================================================
// Base43
// ===========================================================================

TEST(base43_roundtrip_simple) {
    std::vector<uint8_t> input = {0x00, 0x01, 0x02, 0xFF};
    auto encoded = btccw::Base43::encode(input);
    auto decoded = btccw::Base43::decode(encoded);
    ASSERT_EQ(input, decoded);
}

TEST(base43_roundtrip_empty) {
    std::vector<uint8_t> input;
    auto encoded = btccw::Base43::encode(input);
    ASSERT_TRUE(encoded.empty());
    auto decoded = btccw::Base43::decode(encoded);
    ASSERT_TRUE(decoded.empty());
}

TEST(base43_leading_zeros) {
    std::vector<uint8_t> input = {0x00, 0x00, 0x42};
    auto encoded = btccw::Base43::encode(input);
    auto decoded = btccw::Base43::decode(encoded);
    ASSERT_EQ(input, decoded);
}

TEST(base43_charset_valid) {
    // All characters in the encoded output must be from the charset.
    std::vector<uint8_t> data(64);
    for (std::size_t i = 0; i < data.size(); ++i)
        data[i] = static_cast<uint8_t>(i * 7);

    auto encoded = btccw::Base43::encode(data);
    for (char c : encoded) {
        bool found = false;
        for (const char* p = btccw::Base43::kCharset; *p; ++p) {
            if (*p == c) { found = true; break; }
        }
        ASSERT_TRUE(found);
    }
}

TEST(base43_decode_invalid) {
    // '!' is not in the Base43 charset.
    auto decoded = btccw::Base43::decode("HELLO!WORLD");
    ASSERT_TRUE(decoded.empty());
}

// ===========================================================================
// Checksum
// ===========================================================================

TEST(crc32_known_value) {
    // CRC-32 of "123456789" is 0xCBF43926 per the IEEE spec.
    uint32_t crc = btccw::Checksum::crc32("123456789");
    ASSERT_EQ(crc, uint32_t(0xCBF43926));
}

TEST(crc32_empty) {
    uint32_t crc = btccw::Checksum::crc32("");
    ASSERT_EQ(crc, uint32_t(0x00000000));
}

TEST(frame_structure) {
    std::string framed = btccw::Checksum::frame("TESTPAYLOAD");
    // Must start with "KKK " and end with " AR".
    ASSERT_TRUE(framed.substr(0, 4) == "KKK ");
    ASSERT_TRUE(framed.size() >= 4 + 11 + 4 + 3);
    ASSERT_TRUE(framed.substr(framed.size() - 3) == " AR");
}

// ===========================================================================
// Morse
// ===========================================================================

TEST(morse_single_dot) {
    // 'E' is a single dot → [+1]
    auto out = btccw::MorseEncoder::encode("E");
    ASSERT_EQ(out.size(), std::size_t(1));
    ASSERT_EQ(out[0], int8_t(+1));
}

TEST(morse_single_dash) {
    // 'T' is a single dash → [+1, +1, +1]
    auto out = btccw::MorseEncoder::encode("T");
    ASSERT_EQ(out.size(), std::size_t(3));
    for (auto v : out) ASSERT_EQ(v, int8_t(+1));
}

TEST(morse_letter_a) {
    // 'A' = .- → [+1, -1, +1,+1,+1]  (dot, intra-gap, dash)
    auto out = btccw::MorseEncoder::encode("A");
    ASSERT_EQ(out.size(), std::size_t(5));
    ASSERT_EQ(out[0], int8_t(+1));   // dot
    ASSERT_EQ(out[1], int8_t(-1));   // intra-char gap
    ASSERT_EQ(out[2], int8_t(+1));   // dash
    ASSERT_EQ(out[3], int8_t(+1));
    ASSERT_EQ(out[4], int8_t(+1));
}

TEST(morse_word_gap) {
    // "E E" → dot, 7 units OFF, dot
    auto out = btccw::MorseEncoder::encode("E E");
    // Expected: [+1, -1,-1,-1,-1,-1,-1,-1, +1] = 9 units
    ASSERT_EQ(out.size(), std::size_t(9));
    ASSERT_EQ(out[0], int8_t(+1));
    for (int i = 1; i <= 7; ++i)
        ASSERT_EQ(out[i], int8_t(-1));
    ASSERT_EQ(out[8], int8_t(+1));
}

TEST(morse_inter_char_gap) {
    // "EE" → dot, 3 OFF, dot = 5 units
    auto out = btccw::MorseEncoder::encode("EE");
    ASSERT_EQ(out.size(), std::size_t(5));
    ASSERT_EQ(out[0], int8_t(+1));
    ASSERT_EQ(out[1], int8_t(-1));
    ASSERT_EQ(out[2], int8_t(-1));
    ASSERT_EQ(out[3], int8_t(-1));
    ASSERT_EQ(out[4], int8_t(+1));
}

TEST(morse_lookup_unknown) {
    ASSERT_TRUE(btccw::MorseEncoder::lookup('#') == nullptr);
}

TEST(morse_all_base43_chars_mapped) {
    // Every character in the Base43 charset must have a Morse mapping.
    for (const char* p = btccw::Base43::kCharset; *p; ++p) {
        if (*p == ' ') continue;  // space is handled as word gap, not a pattern
        ASSERT_TRUE(btccw::MorseEncoder::lookup(*p) != nullptr);
    }
}

// ===========================================================================
// Transaction (hex utilities only — full validation needs real TX data)
// ===========================================================================

TEST(hex_roundtrip) {
    std::vector<uint8_t> data = {0xDE, 0xAD, 0xBE, 0xEF};
    auto hex = btccw::Transaction::bytes_to_hex(data.data(), data.size());
    ASSERT_EQ(hex, std::string("deadbeef"));
    auto back = btccw::Transaction::hex_to_bytes(hex);
    ASSERT_EQ(data, back);
}

TEST(hex_invalid) {
    auto bad = btccw::Transaction::hex_to_bytes("ZZZZ");
    ASSERT_TRUE(bad.empty());
}

TEST(hex_odd_length) {
    auto bad = btccw::Transaction::hex_to_bytes("abc");
    ASSERT_TRUE(bad.empty());
}

TEST(validate_empty) {
    ASSERT_FALSE(btccw::Transaction::validate(""));
}

TEST(validate_garbage) {
    ASSERT_FALSE(btccw::Transaction::validate("not_a_transaction_at_all"));
}

// ===========================================================================
// Main
// ===========================================================================

int main() {
    std::printf("btc-cw-core tests\n");
    std::printf("==========================================\n");

    std::printf("\n[Base43]\n");
    RUN(base43_roundtrip_simple);
    RUN(base43_roundtrip_empty);
    RUN(base43_leading_zeros);
    RUN(base43_charset_valid);
    RUN(base43_decode_invalid);

    std::printf("\n[Checksum]\n");
    RUN(crc32_known_value);
    RUN(crc32_empty);
    RUN(frame_structure);

    std::printf("\n[Morse]\n");
    RUN(morse_single_dot);
    RUN(morse_single_dash);
    RUN(morse_letter_a);
    RUN(morse_word_gap);
    RUN(morse_inter_char_gap);
    RUN(morse_lookup_unknown);
    RUN(morse_all_base43_chars_mapped);

    std::printf("\n[Transaction]\n");
    RUN(hex_roundtrip);
    RUN(hex_invalid);
    RUN(hex_odd_length);
    RUN(validate_empty);
    RUN(validate_garbage);

    std::printf("\n==========================================\n");
    std::printf("Results: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail > 0 ? 1 : 0;
}
