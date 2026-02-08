#ifndef BTCCW_CHECKSUM_HPP
#define BTCCW_CHECKSUM_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>

namespace btccw {

/// CRC-32 (IEEE 802.3) checksum utilities.
class Checksum {
public:
    /// Compute CRC-32 over raw bytes.
    static uint32_t crc32(const uint8_t* data, std::size_t len) noexcept;

    /// Compute CRC-32 over a string.
    static uint32_t crc32(std::string_view data) noexcept;

    /// Encode a 32-bit value into a 4-character Base43 string.
    static std::string encode_crc(uint32_t crc);

    /// Build a complete protocol frame:
    ///   [PREAMBLE: KKK] [PAYLOAD] [CRC32] [PROSIGN: AR]
    static std::string frame(std::string_view payload);
};

} // namespace btccw

#endif // BTCCW_CHECKSUM_HPP
