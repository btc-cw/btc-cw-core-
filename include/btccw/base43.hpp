#ifndef BTCCW_BASE43_HPP
#define BTCCW_BASE43_HPP

#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace btccw {

/// Base43 codec using the charset: 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +/.:-?
/// Designed to minimise Morse code air-time for Bitcoin transaction payloads.
class Base43 {
public:
    static constexpr char kCharset[] =
        "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ +/.:-?";
    static constexpr std::size_t kBase = 43;

    /// Encode raw bytes into a Base43 string.
    static std::string encode(const uint8_t* data, std::size_t len);
    static std::string encode(const std::vector<uint8_t>& data);

    /// Decode a Base43 string back to raw bytes.
    /// Returns an empty vector on invalid input.
    static std::vector<uint8_t> decode(std::string_view encoded);

private:
    static int char_to_val(char c) noexcept;
};

} // namespace btccw

#endif // BTCCW_BASE43_HPP
