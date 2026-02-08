#include "btccw/checksum.hpp"
#include "btccw/base43.hpp"

#include <array>

namespace btccw {

// ---------------------------------------------------------------------------
// CRC-32 (IEEE 802.3) – table-driven implementation
// ---------------------------------------------------------------------------

static constexpr std::array<uint32_t, 256> make_crc_table() noexcept {
    std::array<uint32_t, 256> table{};
    for (uint32_t i = 0; i < 256; ++i) {
        uint32_t crc = i;
        for (int j = 0; j < 8; ++j) {
            if (crc & 1)
                crc = (crc >> 1) ^ 0xEDB88320u;
            else
                crc >>= 1;
        }
        table[i] = crc;
    }
    return table;
}

static constexpr auto kCrcTable = make_crc_table();

uint32_t Checksum::crc32(const uint8_t* data, std::size_t len) noexcept {
    uint32_t crc = 0xFFFFFFFFu;
    for (std::size_t i = 0; i < len; ++i) {
        crc = kCrcTable[(crc ^ data[i]) & 0xFF] ^ (crc >> 8);
    }
    return crc ^ 0xFFFFFFFFu;
}

uint32_t Checksum::crc32(std::string_view data) noexcept {
    return crc32(reinterpret_cast<const uint8_t*>(data.data()), data.size());
}

// ---------------------------------------------------------------------------
// Encode CRC as 4 Base43 characters (big-endian)
// ---------------------------------------------------------------------------

std::string Checksum::encode_crc(uint32_t crc) {
    // Encode the 4 raw CRC bytes via Base43.
    uint8_t buf[4];
    buf[0] = static_cast<uint8_t>((crc >> 24) & 0xFF);
    buf[1] = static_cast<uint8_t>((crc >> 16) & 0xFF);
    buf[2] = static_cast<uint8_t>((crc >>  8) & 0xFF);
    buf[3] = static_cast<uint8_t>((crc      ) & 0xFF);

    // Base43-encode the 4 bytes.  The result length varies; we pad/truncate
    // to exactly 4 characters for a fixed-width checksum field.
    std::string encoded = Base43::encode(buf, 4);
    if (encoded.size() < 4) {
        encoded.insert(0, 4 - encoded.size(), Base43::kCharset[0]);
    } else if (encoded.size() > 4) {
        encoded = encoded.substr(encoded.size() - 4, 4);
    }
    return encoded;
}

// ---------------------------------------------------------------------------
// Protocol frame assembly
// ---------------------------------------------------------------------------

std::string Checksum::frame(std::string_view payload) {
    std::string out;
    // Rough estimate: "KKK " + payload + " " + 4-char CRC + " AR"
    out.reserve(payload.size() + 16);

    out += "KKK ";
    out += payload;

    uint32_t crc = crc32(payload);
    out += encode_crc(crc);

    out += " AR";
    return out;
}

} // namespace btccw
