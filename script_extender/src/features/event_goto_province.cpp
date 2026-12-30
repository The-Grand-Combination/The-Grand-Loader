#include "features/event_goto_province.h"

#include <cstdint>
#include <map>

#include "game/event_hooks.h"
#include "game/gui.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "log.h"

// Events and their window: docs/re/systems/events.md ("Go to province").
//
// The base game's event_province_window.gui has a button `goto_province_button`, commented out. The exe does
// not have that name: nothing ever handled the button, so it does nothing when it is put back.
//
// After EventWindow_ctor (game/event_hooks.cpp) a window with that button gets a click handler. It calls what
// the game's "Find Province" box calls, CInGameIdler vt slot 0xB0 (0x0064EDD0, thiscall (province id),
// RET 4), which moves the map there. The province is that of the event's scope (CEventWindow+0x10,
// +0x10 in it). Without one (a country event) the button is hidden.
//
// Then the province is selected as a click on the map does it, if it can be picked (its geography +0x2A; not
// the sea): idler vt slot 0xA4 (0x00658EA0, thiscall (force), RET 4) empties the list of what is selected,
// and slot 0x88 (0x00658F00, thiscall (selectable), RET 4) puts the province's selectable part (+0x08) in it
// and calls CProvince_OnClick (0x004B17F0), which opens the province window. It has to be in that list: the
// close button of the province window only empties the list, and that closes the window of a province found
// there. Display only: nothing is saved or sent.

namespace se::features {

namespace {

using game::read;

constexpr const char* kButtonName = "goto_province_button";
constexpr uint32_t kEventWindowProvince = 0x20; // scope +0x10, province id; 0 = none
constexpr uint32_t kIdlerSelect = 0x88;         // vtable slots
constexpr uint32_t kIdlerDeselectAll = 0xA4;
constexpr uint32_t kIdlerGoToProvince = 0xB0;
constexpr uint32_t kProvinceSelectable = 0x08;
constexpr uint32_t kProvinceView = 0x54; // what a click on the province is sent to; null = nothing
constexpr uint32_t kProvinceGeography = 0x5C;
constexpr uint32_t kGeographyPickable = 0x2A; // u8

// The button of each window made -> its province. A closed window's stays until its address is used again.
// Function-local static: first used from a hook (docs/CODING.md, 1). Main thread only.
std::map<uintptr_t, int>& g_provinces() {
    static std::map<uintptr_t, int> v;
    return v;
}

game::Glue g_glue; // one for every button: the game deletes a button without touching its observers

// The part of the province that can be selected, 0 when a click on the map would not select it.
uintptr_t selectable(int province) {
    uintptr_t provinces = read<uintptr_t>(game::world() + game::kWorldProvinces);
    uintptr_t object = read<uintptr_t>(provinces + 4 * province);
    uintptr_t geography = object ? read<uintptr_t>(object + kProvinceGeography) : 0;
    if (!geography || !read<uintptr_t>(object + kProvinceView) ||
        !read<uint8_t>(geography + kGeographyPickable)) {
        return 0;
    }
    return object + kProvinceSelectable;
}

void __fastcall on_click(uintptr_t, void*, uintptr_t button) {
    auto it = g_provinces().find(button);
    uintptr_t idler = read<uintptr_t>(game::world() + game::kWorldIdler);
    if (it == g_provinces().end() || !idler) {
        return;
    }
    using IdlerFn = void(__fastcall*)(uintptr_t, void*, int);
    int province = it->second;
    game::vt<IdlerFn>(idler, kIdlerGoToProvince)(idler, nullptr, province);
    if (uintptr_t target = selectable(province)) {
        game::vt<IdlerFn>(idler, kIdlerDeselectAll)(idler, nullptr, 0);
        game::vt<void(__fastcall*)(uintptr_t, void*, uintptr_t)>(idler, kIdlerSelect)(idler, nullptr, target);
    }
}

void after_window(uintptr_t event_window) {
    uintptr_t window = read<uintptr_t>(event_window + game::kEventWindowWindow);
    uintptr_t button = window ? game::find(window, game::kFindButton, kButtonName) : 0;
    if (!button) {
        return;
    }
    int province = read<int>(event_window + kEventWindowProvince);
    if (province <= 0) {
        game::show(button, false);
        return;
    }
    if (!g_glue.vtable) {
        game::init_glue(g_glue, reinterpret_cast<uintptr_t>(&g_glue), &on_click);
    }
    g_provinces()[button] = province;
    game::observe(button, &g_glue, true);
}

} // namespace

void install_event_goto_province(const Config& config) {
    if (!config.event_goto_province) {
        logf("event_goto_province: disabled");
        return;
    }
    if (!game::add_event_window({nullptr, &after_window})) {
        log_off("event_goto_province: a site of the event hooks was not recognised, off");
        return;
    }
    logf("event_goto_province: active, %s in an event window goes to its province and selects it",
         kButtonName);
}

} // namespace se::features
