#pragma once

#include <cstddef>
#include <cstdint>
#include <string>

#include "game/world.h"

// The windows, buttons and text boxes of the game's GUI, as far as the message popups need them.

namespace cp::features::notice_popups {

// The function in a vtable slot (byte offset) of `object`.
template <typename Fn> Fn vt(uintptr_t object, uint32_t slot) {
    return reinterpret_cast<Fn>(game::read32(game::read32(object) + slot));
}

inline void call(uintptr_t object, uint32_t slot) {
    vt<void(__thiscall*)(uintptr_t)>(object, slot)(object);
}

struct Size {
    int16_t width = 0;
    int16_t height = 0;
};

// The game takes positions and sizes as two i16 in one word.
constexpr uint32_t packed(int x, int y) {
    return static_cast<uint16_t>(x) | static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16;
}

constexpr uint32_t kWindowBackground = 0x248; // button
constexpr uint32_t kTextBoxSprite = 0xA0;

uintptr_t window_of(uintptr_t dialog); // 0 = it has none
Size window_size(uintptr_t window);    // that of its background

// 0 when the window has no such element.
uintptr_t find_button(uintptr_t window, const char* name);
uintptr_t find_text_box(uintptr_t window, const char* name);

std::string text_of(uintptr_t text_box, size_t max);
void set_text(uintptr_t text_box, const std::string& text);
int text_height(uintptr_t text_box);

// The y of a positionType of the .gui files; 0 = there is none.
int gui_y(const char* name);

} // namespace cp::features::notice_popups
