#include <windows.h>

#include <cstdint>
#include <map>
#include <string>

#include "features/treaty_ui/internal.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Diplomacy view: docs/re/systems/diplomacy.md ("Diplomacy UI").
//
// - "Propose Treaty": after CDiplomacyView_Setup (0x00622270, stdcall (view); its calls at 0x0061BE1B and
//   0x0061C096) an 18th diplomacy_option is made as Setup makes the 17 (0x00623C41..0x0062410D): from
//   g_gui by window type (parent: (world+0xB24)->vt[0x3C]), attached to the view's window, placed in the
//   first free cell of the action grid (right of "Command Units" with a wrap count of 2), its
//   action_option bound to our glue (opens the editor); then Setup's ending again: show the window
//   ((view window+0x18)->vt[0x34](), or the 18th is not drawn) and hide the view (slot 4) if it was
//   hidden. The CanPerform call of CDiplomacyView_RefreshActions enables it (at the CMakeCBAction, once
//   per refresh) when a treaty is possible. "Justify war" is untouched.

namespace se::features::treaty_ui {

namespace {

using game::button_text;
using game::enable;
using game::find;
using game::fn;
using game::GameString;
using game::Glue;
using game::kFindButton;
using game::observe;
using game::read;
using game::vt;

constexpr uint32_t kRefreshCanPerform = 0x0062B9FC;
constexpr uint32_t kMakeCbVtable = 0x00E343D4; // CMakeCBAction: one of the 17 actions, refreshed once each
constexpr uint32_t kViewSetup = 0x00622270;    // CDiplomacyView_Setup: stdcall (view), RET 4
constexpr uint32_t kViewSetupCallCtor = 0x0061BE1B;  // its CALL in CDiplomacyView_ctor
constexpr uint32_t kViewSetupCallReset = 0x0061C096; // its CALL in FUN_0061BF70 (the view rebuilt)
constexpr uint32_t kViewWindow = 0x4C;               // the country_diplomacy instance
constexpr uint32_t kViewOwner = 0x54;                // gui owner
constexpr uint32_t kViewSelectedIndex = 0x38C;       // the recipient of every action
constexpr uint32_t kGuiVa = 0x01258A80;              // g_gui
constexpr uint32_t kGuiInstantiate = 0x2C;           // g_gui vt: (const std::string* type, parent) -> window
constexpr uint32_t kGuiPositionType = 0x48;          // g_gui vt: (const std::string* name) -> positionType
constexpr uint32_t kPositionTypeX = 0x64;            // int
constexpr uint32_t kPositionTypeY = 0x68;
constexpr uint32_t kOwnerParent = 0x3C; // (world+0xB24)->vt[0x3C]: the parent of a new window (0x00623C78)
constexpr uint32_t kWindowSetPosition = 0x18; // (packed {i16 x, i16 y})
constexpr uint32_t kWindowGetSize = 0x60;     // (out) -> {i16 x, i16 y}*
constexpr uint32_t kWindowAddChild = 0xBC;    // (const std::string* name, window)
constexpr uint32_t kWindowElement = 0x494;    // Setup calls its vt[0xB0] once the window is placed
constexpr uint32_t kElementPlaced = 0xB0;
constexpr uint32_t kViewHide = 0x10;
constexpr uint32_t kViewTooltipSlot = 0x00E07478; // CDiplomacyView_vftable slot 10
constexpr uint32_t kViewTooltip = 0x0061CA40;     // thiscall (view, Tooltip* ret, element) RET 8 -> ret
constexpr uint32_t kTooltipText = 0x00;           // Tooltip (0x5C): std::string text first
constexpr int kVanillaActions = 17;
constexpr const char* kOptionType = "diplomacy_option";
constexpr const char* kOptionButton = "action_option";
constexpr const char* kOptionName = "se_treaty_option"; // next to action0..action16
constexpr const char* kActionsPosition = "diplomacy_actions_pos";
constexpr const char* kActionsWrap = "diplomacy_actions_wrap_count";

uintptr_t g_can_perform = 0;
uintptr_t g_make_cb_vtable = 0;
uintptr_t g_view_setup = 0;
uintptr_t g_view_tooltip = 0;

struct TreatyButton {
    uintptr_t button = 0;
    Glue glue{};
};
std::map<uintptr_t, TreatyButton>& g_treaty_buttons() { // by view; a node outlives the view's windows
    static std::map<uintptr_t, TreatyButton> m;
    return m;
}

// Click: the editor for the player and the view's selected country.
void __fastcall treaty_button_click(uintptr_t view, void*, uintptr_t) {
    int me = game::player_index();
    int them = read<int>(view + kViewSelectedIndex);
    if (treaty::enabled() && treaty::possible(me, them)) {
        open_editor(read<uintptr_t>(view + kViewOwner), me, them);
    }
}

uintptr_t position_type(uintptr_t gui, const char* name) {
    std::string text = name; // GameString is a view: the string must outlive the call
    GameString game_name(text);
    using FindFn = uintptr_t(__fastcall*)(uintptr_t, void*, const GameString*);
    return vt<FindFn>(gui, kGuiPositionType)(gui, nullptr, &game_name);
}

// An 18th diplomacy_option on the view's window, as CDiplomacyView_Setup makes the 17 vanilla ones.
void add_treaty_button(uintptr_t view) {
    uintptr_t gui = read<uintptr_t>(hooks::exe_va(kGuiVa));
    uintptr_t owner = read<uintptr_t>(view + kViewOwner);
    uintptr_t view_window = read<uintptr_t>(view + kViewWindow);
    uintptr_t ui = read<uintptr_t>(game::world() + game::kWorldIdler);
    if (!gui || !owner || !view_window || !ui || !gui_type_exists(owner, kOptionType)) {
        logf("treaty: no %s window type; no Propose Treaty button", kOptionType);
        return;
    }
    std::string type_text = kOptionType; // 16 characters: GameString points at it
    GameString type(type_text);
    uintptr_t parent = vt<uintptr_t(__fastcall*)(uintptr_t, void*)>(ui, kOwnerParent)(ui, nullptr);
    using MakeFn = uintptr_t(__fastcall*)(uintptr_t, void*, const GameString*, uintptr_t);
    uintptr_t window = vt<MakeFn>(gui, kGuiInstantiate)(gui, nullptr, &type, parent);
    if (!window) {
        logf("treaty: the %s window could not be made; no Propose Treaty button", kOptionType);
        return;
    }
    std::string name_text = kOptionName;
    GameString name(name_text);
    using AddFn = void(__fastcall*)(uintptr_t, void*, const GameString*, uintptr_t);
    vt<AddFn>(view_window, kWindowAddChild)(view_window, nullptr, &name, window);

    // The grid fills column by column; the free cell after 17 is (17 % columns, 17 / columns).
    uintptr_t base = position_type(gui, kActionsPosition);
    uintptr_t wrap = position_type(gui, kActionsWrap);
    int columns = wrap ? read<int>(wrap + kPositionTypeX) : 2;
    columns = columns < 1 ? 1 : columns;
    uint32_t size_out = 0;
    using SizeFn = const int16_t*(__fastcall*)(uintptr_t, void*, uint32_t*);
    const int16_t* size = vt<SizeFn>(window, kWindowGetSize)(window, nullptr, &size_out);
    int x = (base ? read<int>(base + kPositionTypeX) : 0) + size[0] * (kVanillaActions % columns);
    int y = (base ? read<int>(base + kPositionTypeY) : 0) + size[1] * (kVanillaActions / columns);
    uint32_t packed = static_cast<uint16_t>(x) | (static_cast<uint32_t>(static_cast<uint16_t>(y)) << 16);
    vt<void(__fastcall*)(uintptr_t, void*, uint32_t)>(window, kWindowSetPosition)(window, nullptr, packed);
    if (uintptr_t element = read<uintptr_t>(window + kWindowElement)) {
        vt<void(__fastcall*)(uintptr_t, void*)>(element, kElementPlaced)(element, nullptr);
    }
    // Setup ends with (view window + 0x18)->vt[0x34]() (0x00624266), which shows the window and its children,
    // then the view's slot 4 (0x007539D0, hide). Without the show again the 18th is never drawn; without
    // the hide again the diplomacy screen opens by itself when the game starts.
    bool was_visible = game::window_shown(view_window);
    game::show_window(view_window, true);
    if (!was_visible) {
        vt<void(__fastcall*)(uintptr_t, void*)>(view, kViewHide)(view, nullptr);
    }

    TreatyButton& b =
        g_treaty_buttons()[view]; // the glue stays in the map: a button never points at freed memory
    b.button = find(window, kFindButton, kOptionButton);
    game::init_glue(b.glue, view, &treaty_button_click);
    observe(b.button, &b.glue, true);
    button_text(b.button, game::localised("SE_TREATY_BUTTON"));
    enable(b.button, false); // until the first refresh
    logf("treaty: Propose Treaty button at %d,%d (%d columns)%s", x, y, columns,
         b.button ? "" : ", no action_option in it");
}

// Replaces CDiplomacyView slot 10 (0x0061CA40, thiscall (view, Tooltip* ret, element) RET 8, returns ret):
// the vanilla tooltip, whose first string (+0) is the text; over our button the text is
// SE_TREATY_BUTTON_TOOLTIP.
uintptr_t __fastcall view_tooltip(uintptr_t view, void*, uintptr_t ret, uintptr_t element) {
    using TipFn = uintptr_t(__fastcall*)(uintptr_t, void*, uintptr_t, uintptr_t);
    uintptr_t result = reinterpret_cast<TipFn>(g_view_tooltip)(view, nullptr, ret, element);
    auto it = g_treaty_buttons().find(view);
    if (it == g_treaty_buttons().end() || !element || element != it->second.button) {
        return result;
    }
    game::assign_string(ret + kTooltipText, game::localised("SE_TREATY_BUTTON_TOOLTIP"));
    return result;
}

// Replaces both CALLs of CDiplomacyView_Setup: the vanilla setup, then our button.
void __stdcall setup_with_treaty_button(uintptr_t view) {
    uintptr_t setup = g_view_setup;
    __asm {
        push view
        call setup
    }
    if (treaty::enabled()) {
        add_treaty_button(view);
    }
}

// At the CanPerform call of CDiplomacyView_RefreshActions, once per refresh (the CMakeCBAction): the
// button follows whether a treaty is possible between the actions' actor and recipient.
void __stdcall refresh_treaty_button(uintptr_t view, uintptr_t action) {
    auto it = g_treaty_buttons().find(view);
    if (it != g_treaty_buttons().end()) {
        enable(it->second.button,
               treaty::enabled() && treaty::possible(read<int>(action + kActionActorIndex),
                                                     read<int>(action + kActionRecipientIndex)));
    }
}

// Replaces the CALL CanPerform of CDiplomacyView_RefreshActions; ESI = the button's action, (bool); the
// vanilla result is kept for every action.
__declspec(naked) void refresh_thunk() {
    __asm {
        mov eax, [esi]
        cmp eax, g_make_cb_vtable
        jne vanilla
        SE_SAVE_ALL
        push esi
        push dword ptr [ebp + 8]
        call refresh_treaty_button
        SE_RESTORE_ALL
    vanilla:
        jmp g_can_perform
    }
}

} // namespace

bool install_button() {
    g_can_perform = hooks::exe_va(game::kCanPerform);
    g_make_cb_vtable = hooks::exe_va(kMakeCbVtable);
    if (!hooks::redirect_call(hooks::exe_va(kRefreshCanPerform), g_can_perform,
                              reinterpret_cast<uintptr_t>(&refresh_thunk))) {
        logf("treaty: the diplomacy buttons' CanPerform call at %08X is not the expected one",
             kRefreshCanPerform);
        return false;
    }
    g_view_tooltip = hooks::exe_va(kViewTooltip);
    if (!hooks::replace_pointer(hooks::exe_va(kViewTooltipSlot), g_view_tooltip,
                                reinterpret_cast<uintptr_t>(&view_tooltip))) {
        logf("treaty: the diplomacy view's tooltip slot at %08X is not the expected one; no button tooltip",
             kViewTooltipSlot);
    }
    g_view_setup = hooks::exe_va(kViewSetup);
    for (uint32_t site : {kViewSetupCallCtor, kViewSetupCallReset}) {
        if (!hooks::redirect_call(hooks::exe_va(site), g_view_setup,
                                  reinterpret_cast<uintptr_t>(&setup_with_treaty_button))) {
            logf("treaty: the CDiplomacyView_Setup call at %08X is not the expected one; no Propose Treaty "
                 "button",
                 site);
        } else {
            logf("treaty: Propose Treaty button after the CDiplomacyView_Setup call at %08X", site);
        }
    }
    return true;
}

} // namespace se::features::treaty_ui
