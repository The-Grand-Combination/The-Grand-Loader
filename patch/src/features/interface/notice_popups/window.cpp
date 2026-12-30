#include "features/interface/notice_popups/window.h"

#include "game/string.h"
#include "hooks/memory.h"

namespace cp::features::notice_popups {

namespace {

using game::read32;

constexpr uint32_t kDialogWindow = 0x04;
constexpr uint32_t kTextBoxString = 0xDC;
constexpr uint32_t kPositionTypeY = 0x68;
constexpr uint32_t kGuiRva = 0xE58A80; // the CEU3Gui*

// Vtable slots.
constexpr uint32_t kWindowSize = 0x60;      // thiscall (i16 out[2])
constexpr uint32_t kFindButton = 0x34;      // of a window: thiscall (const std::string* name) -> it or 0
constexpr uint32_t kFindTextBox = 0x3C;     // the same
constexpr uint32_t kGuiPositionType = 0x48; // the same, of the CEU3Gui
constexpr uint32_t kTextBoxSize = 0xBC;     // thiscall (i16 out[2])

constexpr uint32_t kStringAssignRva = 0x8ED0;    // thiscall (std::string*; const std::string*, pos, count)
constexpr uint32_t kSpriteSetTextRva = 0x65ECC0; // ESI = sprite, (const std::string*, 0), RET 8

uintptr_t find(uintptr_t object, uint32_t finder, const char* element) {
    game::GameString name = game::view_of(element);
    return vt<uintptr_t(__thiscall*)(uintptr_t, const game::GameString*)>(object, finder)(object, &name);
}

Size size_of(uintptr_t object, uint32_t slot) {
    Size size;
    vt<void*(__thiscall*)(uintptr_t, Size*)>(object, slot)(object, &size);
    return size;
}

} // namespace

uintptr_t window_of(uintptr_t dialog) {
    return read32(dialog + kDialogWindow);
}

Size window_size(uintptr_t window) {
    return size_of(window, kWindowSize);
}

uintptr_t find_button(uintptr_t window, const char* name) {
    return find(window, kFindButton, name);
}

uintptr_t find_text_box(uintptr_t window, const char* name) {
    return find(window, kFindTextBox, name);
}

std::string text_of(uintptr_t text_box, size_t max) {
    return game::string_at(text_box + kTextBoxString, max);
}

void set_text(uintptr_t text_box, const std::string& text) {
    game::GameString value(text);
    using AssignFn = void(__thiscall*)(uintptr_t, const game::GameString*, size_t, size_t);
    reinterpret_cast<AssignFn>(hooks::exe_addr(kStringAssignRva))(text_box + kTextBoxString, &value, 0,
                                                                  SIZE_MAX);
    uintptr_t sprite = read32(text_box + kTextBoxSprite);
    uintptr_t set_sprite_text = hooks::exe_addr(kSpriteSetTextRva);
    const game::GameString* argument = &value;
    __asm {
        push esi
        mov esi, sprite
        push 0
        push argument
        call set_sprite_text
        pop esi
    }
}

int text_height(uintptr_t text_box) {
    return size_of(text_box, kTextBoxSize).height;
}

int gui_y(const char* name) {
    uintptr_t gui = read32(hooks::exe_addr(kGuiRva));
    uintptr_t type = gui ? find(gui, kGuiPositionType, name) : 0;
    return type ? static_cast<int>(read32(type + kPositionTypeY)) : 0;
}

} // namespace cp::features::notice_popups
