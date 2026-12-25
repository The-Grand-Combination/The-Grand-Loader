#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>

#include "tgl/support/game_string.h"

namespace cp::game {

using tgl::GameString;

constexpr uint32_t kStringSizeOffset = offsetof(GameString, size);
constexpr uint32_t kStringCapacityOffset = offsetof(GameString, capacity);

// A string for the game to read; `text` must outlive the call (GameString).
inline GameString view_of(const char* text, size_t length) {
    return GameString(text, length);
}
inline GameString view_of(const char* text) {
    return view_of(text, std::strlen(text));
}

// A copy of the game's std::string at `at`, at most `max` characters (names for logs and reports).
inline std::string string_at(uintptr_t at, size_t max) {
    return GameString::copy(at, max);
}

} // namespace cp::game
