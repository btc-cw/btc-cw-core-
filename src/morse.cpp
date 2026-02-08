#include "btccw/morse.hpp"

#include <cctype>

namespace btccw {

// ---------------------------------------------------------------------------
// ITU Morse code table
// Covers: A-Z, 0-9, and punctuation from the Base43 charset plus prosigns.
// ---------------------------------------------------------------------------

struct MorseEntry {
    char     ch;
    const char* pattern;  // '.' = dit, '-' = dah
};

static constexpr MorseEntry kMorseTable[] = {
    // Letters
    {'A', ".-"},     {'B', "-..."},   {'C', "-.-."},  {'D', "-.."},
    {'E', "."},      {'F', "..-."},   {'G', "--."},   {'H', "...."},
    {'I', ".."},     {'J', ".---"},   {'K', "-.-"},   {'L', ".-.."},
    {'M', "--"},     {'N', "-."},     {'O', "---"},   {'P', ".--."},
    {'Q', "--.-"},   {'R', ".-."},    {'S', "..."},   {'T', "-"},
    {'U', "..-"},    {'V', "...-"},   {'W', ".--"},   {'X', "-..-"},
    {'Y', "-.--"},   {'Z', "--.."},

    // Digits
    {'0', "-----"}, {'1', ".----"}, {'2', "..---"}, {'3', "...--"},
    {'4', "....-"}, {'5', "....."}, {'6', "-...."}, {'7', "--..."},
    {'8', "---.."}, {'9', "----."},

    // Punctuation used in Base43 charset
    {'+', ".-.-."},   // Plus (prosign AR)
    {'/', "-..-."},   // Slash
    {'.', ".-.-.-"},  // Period / Full stop
    {':', "---..."},  // Colon
    {'-', "-....-"},  // Hyphen
    {'?', "..--.."},  // Question mark
};

static constexpr std::size_t kTableSize =
    sizeof(kMorseTable) / sizeof(kMorseTable[0]);

// ---------------------------------------------------------------------------
// Lookup
// ---------------------------------------------------------------------------

const char* MorseEncoder::lookup(char c) noexcept {
    char upper = static_cast<char>(std::toupper(static_cast<unsigned char>(c)));
    for (std::size_t i = 0; i < kTableSize; ++i) {
        if (kMorseTable[i].ch == upper) {
            return kMorseTable[i].pattern;
        }
    }
    return nullptr;
}

// ---------------------------------------------------------------------------
// Low-level helpers
// ---------------------------------------------------------------------------

void MorseEncoder::append_units(std::vector<int8_t>& out, int8_t value, int count) {
    out.insert(out.end(), static_cast<std::size_t>(count), value);
}

void MorseEncoder::append_element(std::vector<int8_t>& out, char element) {
    int duration = (element == '-') ? kDash : kDot;
    append_units(out, +1, duration);
}

// ---------------------------------------------------------------------------
// Full string encoding
// ---------------------------------------------------------------------------

std::vector<int8_t> MorseEncoder::encode(std::string_view text) {
    std::vector<int8_t> out;
    // Pre-allocate: average ~10 units per character is a reasonable estimate.
    out.reserve(text.size() * 10);

    bool need_gap = false;   // true when the next printable char needs a gap
    bool pending_word = false; // true when a space was seen (word gap needed)

    for (char c : text) {
        // Space → set pending word gap.
        if (c == ' ') {
            if (need_gap) {
                pending_word = true;
            }
            continue;
        }

        const char* pattern = lookup(c);
        if (!pattern) continue;  // skip unmapped characters

        // Emit gap before this character.
        if (need_gap) {
            int gap = pending_word ? kWordGap : kInterCharGap;
            append_units(out, -1, gap);
            pending_word = false;
        }

        // Emit Morse elements for this character.
        bool first_element = true;
        for (const char* p = pattern; *p; ++p) {
            if (!first_element) {
                append_units(out, -1, kIntraCharGap);
            }
            append_element(out, *p);
            first_element = false;
        }

        need_gap = true;
    }

    return out;
}

} // namespace btccw
