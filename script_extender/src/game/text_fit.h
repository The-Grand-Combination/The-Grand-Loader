#pragma once

#include <array>
#include <string>
#include <string_view>

// Cuts a text to what a text box of the game's interface shows. No game memory: tests/test_text_fit.cpp.

namespace se::game {

// Pixels each character advances, by its byte.
using FontWidths = std::array<int, 256>;

// Of a bitmap font's description (gfx/fonts/<name>.fnt); `fallback` for every character it does not give.
FontWidths parse_font_widths(std::string_view fnt, int fallback);

// `text` when it takes at most `lines` lines of `width` pixels, wrapped at spaces; otherwise its start and
// "...", which does. A colour (\xA7 and a letter) left open by the cut is closed.
std::string fit_text(const std::string& text, const FontWidths& widths, int width, int lines);

} // namespace se::game
