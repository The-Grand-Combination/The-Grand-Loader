#pragma once

#include <cstdint>
#include <string>

#include "game/objects.h"
#include "hooks/memory.h"

// The game's GUI objects, for the features that add controls to a window. Layouts and addresses:
// docs/re/systems/ui-console.md and diplomacy.md ("Diplomacy UI"), docs/re/symbols.

namespace se::game {

// Window finders (vtable slots): thiscall (const std::string*) -> element or 0
constexpr uint32_t kFindButton = 0x34;
constexpr uint32_t kFindTextBox = 0x3C;
constexpr uint32_t kFindEditBox = 0x40;
constexpr uint32_t kFindIcon = 0x44;
constexpr uint32_t kFindSubWindow = 0x6C; // the game logs a warning when there is none

uintptr_t find(uintptr_t window, uint32_t finder, const std::string& name);

// Buttons and icons; every function accepts 0 (an element the .gui does not have).
void button_call(uintptr_t button, uint32_t slot);
void button_text(uintptr_t button, const std::string& text);
void show(uintptr_t button, bool visible);
void enable(uintptr_t button, bool on);
void set_frame(uintptr_t button, int frame);               // 1-based
void set_text(uintptr_t textbox, const std::string& text); // of an instantTextBoxType, never of a button

// The sprite type of a .gfx file by name, or 0; a new sprite of it, or 0; and the sprite a button draws,
// which the button owns: setting one deletes the one before.
uintptr_t find_sprite_type(const std::string& name);
uintptr_t new_sprite(const std::string& type_name);
uintptr_t button_sprite(uintptr_t button);
void set_button_sprite(uintptr_t button, uintptr_t sprite);

// Edit boxes; show() works on them as on buttons. A click gives one the keyboard: the GUI hands it every key
// before the shortcuts of the buttons, while it is visible (CGui_ProcessEvents).
std::string edit_text(uintptr_t edit);
void set_edit_text(uintptr_t edit, const std::string& text);
void unfocus_edit(uintptr_t edit); // keys go to the shortcuts again

// The keys held now, as the game reads them for a click.
bool ctrl_held();
bool shift_held();

// Windows: shown with all their children (hide those that should not be, after it), or hidden with them.
void show_window(uintptr_t window, bool visible);
bool window_shown(uintptr_t window);

// Assigns `text` to the game string at `at` (std::string::assign: the game's own allocation).
void assign_string(uintptr_t at, const std::string& text);

// The game's button observer (CButtonObserverGlue, 0x2C bytes): a click calls handlers[kGlueClickWithButton]
// as thiscall (owner; button). It must outlive the button, or be removed from it.
struct Glue {
    uintptr_t vtable = 0;
    uintptr_t owner = 0;
    uintptr_t handlers[9] = {};
};
static_assert(sizeof(Glue) == 0x2C, "glue");
constexpr int kGlueClickWithButton = 6; // +0x20

using ClickHandler = void(__fastcall*)(uintptr_t owner, void*, uintptr_t button);
void init_glue(Glue& glue, uintptr_t owner, ClickHandler on_click);
void observe(uintptr_t button, Glue* glue, bool add);

} // namespace se::game
