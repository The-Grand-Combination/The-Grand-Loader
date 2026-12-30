#pragma once

#include <cstddef>
#include <string>

namespace cp::features::notice_popups {

// `text` cut after a word at `length` bytes at most, never inside a colour code (0xA7 and a letter), and
// "...".
std::string cut_text(const std::string& text, size_t length);

} // namespace cp::features::notice_popups
