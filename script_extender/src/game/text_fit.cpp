#include "game/text_fit.h"

#include <cstdlib>

namespace se::game {

namespace {

constexpr char kColour = '\xA7';
constexpr const char* kEllipsis = "...";

// The number after `name` in `line`, or `missing`.
int field(std::string_view line, std::string_view name, int missing) {
    size_t at = line.find(name);
    return at == std::string_view::npos ? missing
                                        : std::atoi(std::string(line.substr(at + name.size(), 12)).c_str());
}

std::string cut_at(const std::string& text, size_t end) {
    std::string cut = text.substr(0, end) + kEllipsis;
    return cut.find(kColour) == std::string::npos ? cut : cut + kColour + "!";
}

} // namespace

FontWidths parse_font_widths(std::string_view fnt, int fallback) {
    FontWidths widths;
    widths.fill(fallback);
    widths['\r'] = 0;
    while (!fnt.empty()) {
        size_t end = fnt.find('\n');
        std::string_view line = fnt.substr(0, end);
        fnt.remove_prefix(end == std::string_view::npos ? fnt.size() : end + 1);
        int id = line.substr(0, 5) == "char " ? field(line, " id=", -1) : -1;
        if (id >= 0 && id < 256) {
            widths[static_cast<size_t>(id)] = field(line, " xadvance=", fallback);
        }
    }
    return widths;
}

std::string fit_text(const std::string& text, const FontWidths& widths, int width, int lines) {
    auto advance = [&](char c) { return widths[static_cast<unsigned char>(c)]; };
    const int ellipsis = 3 * advance('.');
    int line = 1;
    int used = 0;   // pixels of the current line
    size_t cut = 0; // the longest start that still has room for the ellipsis
    size_t i = 0;
    while (i < text.size()) {
        if (text[i] == '\n') {
            ++i;
            used = 0;
            if (++line > lines) {
                return text.find_first_not_of(" \r\n", i) == std::string::npos ? text : cut_at(text, cut);
            }
            continue;
        }
        if (text[i] == ' ') {
            used += advance(' ');
            ++i;
            continue;
        }
        size_t start = i;
        int word = 0;
        size_t part = i; // the end of what fits of a word wider than the box
        for (; i < text.size() && text[i] != ' ' && text[i] != '\n'; ++i) {
            if (text[i] == kColour && i + 1 < text.size()) {
                ++i;
                continue;
            }
            word += advance(text[i]);
            if (word + ellipsis <= width) {
                part = i + 1;
            }
        }
        if (used > 0 && used + word > width) {
            used = 0;
            if (++line > lines) {
                return cut_at(text, cut);
            }
        }
        if (word > width) {
            return cut_at(text, part > start ? part : cut);
        }
        used += word;
        if (used + ellipsis <= width) {
            cut = i;
        }
    }
    return text;
}

} // namespace se::game
