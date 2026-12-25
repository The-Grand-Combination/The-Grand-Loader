#include <cstdint>
#include <cstring>
#include <string>

#include "features/treaty_ui/internal.h"
#include "game/objects.h"
#include "game/script.h"
#include "hooks/memory.h"
#include "log.h"

// Dialogs of our own: docs/re/systems/diplomacy.md ("Diplomacy UI").

namespace se::features::treaty_ui {

namespace {

using game::fn;
using game::GameString;
using game::read;
using game::vt;

constexpr uint32_t kDialogCtor = 0x00640680;     // ECX = gui owner, (this, const std::string* type)
constexpr uint32_t kDialogDtorBody = 0x00640880; // ECX = this
constexpr uint32_t kDialogIsActive = 0x006409B0; // slot 1 of the base
constexpr uint32_t kDialogVtable = 0x00E08694;   // CEU3Dialog_vftable, 18 slots
constexpr uint32_t kDialogBaseSize = 0x68;
constexpr uint32_t kAddDialog = 0x006480E0;     // GuiOwner_AddDialog: ESI = owner, (dialog)
constexpr uint32_t kSetLeftShield = 0x00641630; // ECX = window, EAX = &{tag, index}
constexpr uint32_t kSetRightShield = 0x006416A0;
constexpr uint32_t kOwnerGui = 0x34;      // gui owner vt: the GUI
constexpr uint32_t kGuiTypes = 0x34;      // gui + 0x34: type table, vt[4](const std::string*) -> type
constexpr uint32_t kCbSpriteIndex = 0x0C; // the frame of GFX_diplo_wargoal_icons (as CGoalEntry shows it)

void shield(uintptr_t window, uint32_t setter, int country) {
    uint32_t ref[2] = {read<uint32_t>(game::country(country) + game::kCountryTag),
                       static_cast<uint32_t>(country)};
    uint32_t* ref_ptr = ref;
    uintptr_t f = hooks::exe_va(setter);
    __asm {
        mov ecx, window
        mov eax, ref_ptr
        call f
    }
}

} // namespace

void cb_icon(uintptr_t icon, uintptr_t cb) {
    game::show(icon, cb != 0);
    if (icon && cb) {
        game::set_frame(icon, read<int>(cb + kCbSpriteIndex));
    }
}

void left_shield(uintptr_t window, int country) {
    shield(window, kSetLeftShield, country);
}

void right_shield(uintptr_t window, int country) {
    shield(window, kSetRightShield, country);
}

bool gui_type_exists(uintptr_t owner, const char* type) {
    uintptr_t gui = vt<uintptr_t(__fastcall*)(uintptr_t, void*)>(owner, kOwnerGui)(owner, nullptr);
    uintptr_t types = gui + kGuiTypes;
    std::string name = type;
    GameString game_name(name);
    using LookupFn = uintptr_t(__fastcall*)(uintptr_t, void*, const GameString*);
    return vt<LookupFn>(types, 4)(types, nullptr, &game_name) != 0;
}

uintptr_t new_dialog(uintptr_t owner, const char* type, DialogVtable& vtable, size_t extra) {
    if (!gui_type_exists(owner, type)) {
        logf("treaty: the window type %s is not loaded", type);
        return 0;
    }
    void* memory = game::game_new(kDialogBaseSize + extra);
    if (!memory) {
        return 0;
    }
    std::memset(static_cast<uint8_t*>(memory) + kDialogBaseSize, 0, extra);
    std::string name = type;
    GameString game_name(name);
    using CtorFn = uintptr_t(__fastcall*)(uintptr_t, void*, void*, const GameString*);
    fn<CtorFn>(kDialogCtor)(owner, nullptr, memory, &game_name);
    auto dialog = reinterpret_cast<uintptr_t>(memory);
    *reinterpret_cast<uintptr_t*>(dialog) = reinterpret_cast<uintptr_t>(&vtable[1]);
    return dialog;
}

void add_dialog(uintptr_t owner, uintptr_t dialog) {
    vt<void(__fastcall*)(uintptr_t, void*)>(dialog, 0x28)(dialog, nullptr);
    uintptr_t f = hooks::exe_va(kAddDialog);
    __asm {
        push esi
        mov esi, owner
        push dialog
        call f
        pop esi
    }
}

void destroy_dialog_base(uintptr_t dialog, int flags) {
    using DtorFn = void(__fastcall*)(uintptr_t, void*);
    fn<DtorFn>(kDialogDtorBody)(dialog, nullptr);
    if (flags & 1) {
        game::game_delete(reinterpret_cast<void*>(dialog));
    }
}

void delete_action(uintptr_t action) {
    if (action) {
        vt<void(__fastcall*)(uintptr_t, void*, int)>(action, 0)(action, nullptr, 1);
    }
}

bool dialog_active(uintptr_t dialog) {
    return fn<bool(__fastcall*)(uintptr_t, void*)>(kDialogIsActive)(dialog, nullptr);
}

void build_vtable(DialogVtable& storage, uintptr_t dtor, uintptr_t update, uintptr_t agree,
                  uintptr_t decline) {
    uintptr_t base = hooks::exe_va(kDialogVtable);
    storage[0] = read<uintptr_t>(base - 4);
    for (uint32_t i = 0; i < kDialogSlots; ++i) {
        storage[i + 1] = read<uintptr_t>(base + i * 4);
    }
    storage[0 + 1] = dtor;
    if (update) {
        storage[1 + 1] = update;
    }
    storage[6 + 1] = agree;
    storage[7 + 1] = decline;
}

} // namespace se::features::treaty_ui
