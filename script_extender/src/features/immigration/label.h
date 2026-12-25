#pragma once

#include <string>
#include <string_view>

namespace se::features {

// `text` without the game's colour codes (0xA7 and the character after it).
inline std::string without_colours(const std::string& text) {
    std::string out;
    for (size_t i = 0; i < text.size(); ++i) {
        if (static_cast<unsigned char>(text[i]) == 0xA7) {
            ++i;
        } else {
            out += text[i];
        }
    }
    return out;
}

// `text` for a search: lower case, without accents or colour codes (the game's texts are Windows-1252).
inline std::string search_form(const std::string& text) {
    // 0xC0-0xDF; 0xE0-0xFF are the same letters in lower case
    constexpr std::string_view kLatin = "aaaaaaaceeeeiiiidnooooo*ouuuuyts";
    std::string out;
    for (char c : without_colours(text)) {
        unsigned char u = static_cast<unsigned char>(c);
        if (u >= 0xC0) {
            c = kLatin[(u - 0xC0) & 0x1F];
        } else if (c >= 'A' && c <= 'Z') {
            c = static_cast<char>(c - 'A' + 'a');
        } else if (u == 0x8A || u == 0x9A) {
            c = 's';
        } else if (u == 0x8E || u == 0x9E) {
            c = 'z';
        }
        out += c;
    }
    return out;
}

// What a culture's button shows: the first letter of its name. The tooltip has the whole name.
inline std::string culture_label(const std::string& name) {
    return without_colours(name).substr(0, 1);
}

} // namespace se::features
