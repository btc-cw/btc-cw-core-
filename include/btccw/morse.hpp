#ifndef BTCCW_MORSE_HPP
#define BTCCW_MORSE_HPP

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace btccw {

/// Morse code timing engine.
///
/// Output is a std::vector<int8_t> where:
///   +1  = signal ON  (key down)
///   -1  = signal OFF (key up)
///
/// Each element represents one timing unit.  A dash at 20 WPM (~60 ms/unit)
/// would produce three consecutive +1 entries, for example.
class MorseEncoder {
public:
    // Timing constants (in units)
    static constexpr int kDot           = 1;
    static constexpr int kDash          = 3;
    static constexpr int kIntraCharGap  = 1;  // gap between elements of same char
    static constexpr int kInterCharGap  = 3;  // gap between characters
    static constexpr int kWordGap       = 7;  // gap between words (space char)

    /// Encode a full string into a Morse timing array.
    static std::vector<int8_t> encode(std::string_view text);

    /// Look up the Morse pattern for a single character.
    /// Returns nullptr if the character has no mapping.
    static const char* lookup(char c) noexcept;

private:
    /// Append the timing for a single Morse element ('.' or '-') to `out`.
    static void append_element(std::vector<int8_t>& out, char element);

    /// Append `count` copies of `value` to `out`.
    static void append_units(std::vector<int8_t>& out, int8_t value, int count);
};

} // namespace btccw

#endif // BTCCW_MORSE_HPP
