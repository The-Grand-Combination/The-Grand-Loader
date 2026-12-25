#include "features/immigration/window.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <map>
#include <string>
#include <vector>

#include "features/immigration/choices.h"
#include "features/immigration/cost.h"
#include "features/immigration/label.h"
#include "features/immigration/options.h"
#include "game/gui.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The "Direct Immigration" window of the province view: docs/re/systems/buildings.md ("The province
// window"). CProvinceView: +0x20 window, +0x24 province shown, +0x28 CNationalFocusView (+0 its window),
// +0x2C the factory panel (+0x60 its window).
//
// The controls are plain children of province_view, declared by the mod's interface/province_interface.gui:
// the button `direct_immigration` in province_view_header and the window `direct_immigration_window` with
// `di_item_<row>_<slot>`, `di_prev_<row>`, `di_next_<row>`, `close_button`, `cancel_button` and the text
// `di_count`. Without the button the options cannot be reached.
//
// - After CProvinceView_Build (0x0073DA70, stdcall (view) RET 4; its CALLs at 0x0073D2E7 in the constructor
//   and 0x0073DA5F in the reset, vtable slot 0) the controls are found and our observer is put on the
//   buttons. Build ends by tagging every child "province_view" (0x0073DB57), which is what routes their
//   tooltips to CProvinceView_OnTooltip.
// - CProvinceView_Show (0x0073D4E0, ESI = view, plain RET) shows the view with all its children, hides
//   national_focus_window again and ends with CProvinceView_FrameUpdate (0x0073F300, stdcall (view) RET 4)
//   at 0x0073D58C: ours is hidden there too. So another province closes the window, as it closes the focus
//   window. Closing it is the same call, as in the focus window's close (0x00748750).
// - The other CALL of CProvinceView_FrameUpdate (0x006541B1, once per frame while the view is shown) keeps
//   the button enabled in the player's own provinces only.
// - Opening does what the national focus button does (0x00748550): hides province_buildings,
//   province_statistics and the factory panel, then shows the window.
// - CProvinceView_OnTooltip (0x007443D0, stdcall (view, Tooltip* ret, element) RET 0xC -> ret; its CALLs at
//   0x0070AC16 and 0x0070ACE4): over our buttons the text (Tooltip+0) is ours.
//
// - Clicking an option posts an order (choices.cpp); the window only reads what is in
//   force and draws again when that changes. It changes nothing in the world itself. "Remove Direction"
//   clears the province, and with Ctrl held the whole country.
// - The button of the header shows frame 2, yellow, while the province shown has a choice in force.
// - Each row whose options do not fit has a search box, `di_search_<row>` (editBoxType) on the icon
//   `di_search_tile_<row>`, read every frame. Clicking it gives it the keyboard; hiding the window takes it
//   back.
//
// Nothing here knows a mod's content: the pop types come from the game's own list, with their localised
// names, and their buttons are GFX_pops_mini, the active mod's icon strip, at the type's `sprite` - as the
// game draws them. An icon `di_tile_<row>_<slot>` is the background of each, and of the culture buttons. A
// chosen option is shown by a second set of frames: of the strip or of the tile.

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

constexpr uint32_t kBuild = 0x0073DA70;
constexpr uint32_t kBuildCalls[] = {0x0073D2E7, 0x0073DA5F};
constexpr uint32_t kFrameUpdate = 0x0073F300;
constexpr uint32_t kFrameUpdateCallShow = 0x0073D58C;
constexpr uint32_t kFrameUpdateCallFrame = 0x006541B1;
constexpr uint32_t kTooltip = 0x007443D0;
constexpr uint32_t kTooltipCalls[] = {0x0070AC16, 0x0070ACE4};
constexpr uint32_t kShow = 0x0073D4E0;
constexpr uint32_t kCloseFocusWindow = 0x00748750; // CProvinceView_CloseFocusWindow: thiscall (view)

constexpr uint32_t kViewWindow = 0x20;
constexpr uint32_t kViewProvince = 0x24;
constexpr uint32_t kViewFocus = 0x28;
constexpr uint32_t kViewFactoryPanel = 0x2C;
constexpr uint32_t kFactoryPanelWindow = 0x60;
constexpr uint32_t kWindowClose = 0x24; // window vt: what the focus button calls on the factory panel
constexpr uint32_t kTooltipText = 0x00; // Tooltip (0x5C): std::string text first

constexpr int kSlots = 22;           // two lines of 11 in the .gui
constexpr size_t kSearchLength = 10; // what fits in the box

// Frames of GFX_direct_immigration_strip (the mod's direct_immigration.gfx)
constexpr int kFramesChosen = 4; // 1-4: the options (options.cpp), 5-8: the same, chosen
// Tiles: 1, and 2 = chosen

struct Row {
    uintptr_t items[kSlots] = {};
    uintptr_t tiles[kSlots] = {}; // the icon behind the button, but for the pinned ones
    uintptr_t prev = 0;
    uintptr_t next = 0;
    std::vector<Option> options;
    std::vector<int> found; // the options that match the search, after the pinned ones
    uintptr_t search = 0;   // edit box, and the icon behind it; hidden when every option fits
    uintptr_t search_tile = 0;
    std::string typed; // its text last seen
    int page = 0;
};

// The province view's controls. The game makes one view; a rebuilt one replaces them.
struct Panel {
    uintptr_t view = 0; // 0: no view, or its .gui has no button of ours
    uintptr_t button = 0;
    uintptr_t window = 0;
    uintptr_t close = 0;
    uintptr_t cancel = 0;
    uintptr_t count = 0;  // text box: choices in use / allowed
    int shown_limit = -1; // what the window shows now
    unsigned shown_version = 0;
    Row rows[kRows];
    game::Glue glue;
};

// Function-local: built from a hook, never under the loader lock. Never destroyed while a button observes it.
Panel& panel() {
    static Panel p;
    return p;
}

bool g_log = false;
uintptr_t g_build = 0;
uintptr_t g_frame_update = 0;
uintptr_t g_tooltip = 0;

constexpr const char* kCostKey = "DIRECT_IMMIGRATION_COST";
constexpr const char* kChosenKey = "DIRECT_IMMIGRATION_CHOSEN";
constexpr const char* kFullKey = "DIRECT_IMMIGRATION_FULL";
constexpr const char* kRemoveTooltipKey = "DIRECT_IMMIGRATION_REMOVE_TOOLTIP";
constexpr const char* kRemoveAllTooltipKey = "DIRECT_IMMIGRATION_REMOVE_ALL_TOOLTIP";
constexpr const char* kCountTooltipKey = "DIRECT_IMMIGRATION_COUNT_TOOLTIP";
constexpr const char* kButtonTooltipKey = "DIRECT_IMMIGRATION_BUTTON_TOOLTIP";
constexpr const char* kSearchTooltipKey = "DIRECT_IMMIGRATION_SEARCH_TOOLTIP";

// --- The window ---------------------------------------------------------------------------------------

int pinned(int row) {
    return row < 2 ? kPinnedCultures : 0;
}

int page_count(const Row& row, int fixed) {
    int found = static_cast<int>(row.found.size());
    int per_page = kSlots - fixed;
    return found <= per_page ? 1 : (found + per_page - 1) / per_page;
}

// The option shown at `slot` of row `r` on its current page, or null.
const Option* option_at(const Panel& p, int r, int slot) {
    const Row& row = p.rows[r];
    int fixed = pinned(r);
    int index = slot;
    if (slot >= fixed) {
        int place = slot - fixed + row.page * (kSlots - fixed);
        index = place < static_cast<int>(row.found.size()) ? row.found[static_cast<size_t>(place)] : -1;
    }
    return index >= 0 && index < static_cast<int>(row.options.size())
               ? &row.options[static_cast<size_t>(index)]
               : nullptr;
}

// Finds what matches the row's search text, and goes to the first page of it.
void search_row(Panel& p, int r) {
    Row& row = p.rows[r];
    std::string wanted = search_form(row.typed);
    row.found.clear();
    for (int i = pinned(r); i < static_cast<int>(row.options.size()); ++i) {
        if (row.options[static_cast<size_t>(i)].search.find(wanted) != std::string::npos) {
            row.found.push_back(i);
        }
    }
    row.page = 0;
}

uintptr_t shown_province(const Panel& p) {
    return read<uintptr_t>(p.view + kViewProvince);
}

bool chosen_now(const Panel& p, const Option& option) {
    return is_chosen(game::player_index(), shown_province(p), option.action, option.target, option.object);
}

void refresh_row(Panel& p, int r) {
    Row& row = p.rows[r];
    for (int slot = 0; slot < kSlots; ++slot) {
        const Option* option = option_at(p, r, slot);
        uintptr_t item = row.items[slot];
        game::show(item, option != nullptr);
        game::show(row.tiles[slot], option != nullptr);
        if (!option) {
            continue;
        }
        bool chosen = chosen_now(p, *option);
        if (option->target == Target::kPopType) {
            game::set_frame(item, option->frame);
            game::set_frame(row.tiles[slot], chosen ? 2 : 1);
        } else if (option->target == Target::kCulture) {
            game::button_text(item, option->label);
            game::set_frame(row.tiles[slot], chosen ? 2 : 1);
        } else {
            game::set_frame(item, option->frame + (chosen ? kFramesChosen : 0));
        }
    }
    int pages = page_count(row, pinned(r));
    game::show(row.prev, pages > 1);
    game::show(row.next, pages > 1);
    game::enable(row.prev, row.page > 0);
    game::enable(row.next, row.page + 1 < pages);
}

// What depends on the choices in force: the options shown, the count and the button that removes them.
void refresh_choices(Panel& p) {
    p.shown_version = version();
    p.shown_limit = limit(game::player_index());
    for (int r = 0; r < kRows; ++r) {
        refresh_row(p, r);
    }
    game::set_text(p.count,
                   std::to_string(used(game::player_index())) + " / " + std::to_string(p.shown_limit));
}

// With Ctrl held "Remove Direction" is for the whole country.
void refresh_cancel(const Panel& p) {
    game::enable(p.cancel, any_chosen(game::player_index(), shown_province(p)) ||
                               (game::ctrl_held() && used(game::player_index()) > 0));
}

// The player clicked `option`: chosen for the province shown, or no longer.
void choose(const Panel& p, const Option& option) {
    bool chosen = chosen_now(p, option);
    if (g_log) {
        static const char* const kTargets[] = {"accepted", "unaccepted", "culture", "pop type"};
        logf("direct_immigration: province %d: %s %s %s %s", read<int>(shown_province(p) + game::kProvinceId),
             chosen ? "stop" : "start",
             option.action == Action::kAttract ? "attracting" : "encouraging the emigration of",
             kTargets[static_cast<int>(option.target)], option.name.c_str());
    }
    request(chosen ? Operation::kRemove : Operation::kAdd, option.action, option.target, option.object,
            shown_province(p));
}

// Once per frame: what was typed since the last one.
void read_searches(Panel& p) {
    for (int r = 0; r < kRows; ++r) {
        Row& row = p.rows[r];
        if (!row.search) {
            continue;
        }
        std::string text = game::edit_text(row.search);
        if (text.size() > kSearchLength) {
            text.resize(kSearchLength);
            game::set_edit_text(row.search, text);
        }
        if (text != row.typed) {
            row.typed = text;
            search_row(p, r);
            refresh_row(p, r);
        }
    }
}

void hide_window(Panel& p) {
    for (Row& row : p.rows) {
        game::unfocus_edit(row.search);
    }
    game::show_window(p.window, false);
}

bool own_province(uintptr_t view) {
    uintptr_t province = read<uintptr_t>(view + kViewProvince);
    return province && game::player_index() > 0 &&
           read<int>(province + game::kProvinceOwner) == game::player_index() &&
           read<uintptr_t>(province + game::kProvinceState) != 0;
}

bool focus_window_shown(uintptr_t view) {
    uintptr_t focus = read<uintptr_t>(view + kViewFocus);
    return focus && game::window_shown(read<uintptr_t>(focus));
}

// The parts of the view that the window covers.
void hide_covered(uintptr_t view) {
    for (const char* name : {"province_buildings", "province_statistics"}) {
        uintptr_t part = game::find(read<uintptr_t>(view + kViewWindow), game::kFindSubWindow, name);
        if (game::window_shown(part)) {
            game::show_window(part, false);
        }
    }
}

void close_window(uintptr_t view) {
    uintptr_t show = hooks::exe_va(kShow);
    __asm {
        push esi
        mov esi, view
        call show
        pop esi
    }
}

void open_window(Panel& p) {
    using ViewFn = void(__fastcall*)(uintptr_t, void*);
    if (focus_window_shown(p.view)) {
        game::fn<ViewFn>(kCloseFocusWindow)(p.view, nullptr);
    }
    for (int r = 0; r < kRows; ++r) {
        p.rows[r].options = options_of(r);
    }
    hide_covered(p.view);
    if (uintptr_t factory = read<uintptr_t>(p.view + kViewFactoryPanel)) {
        uintptr_t factory_window = read<uintptr_t>(factory + kFactoryPanelWindow);
        if (game::window_shown(factory_window)) {
            game::vt<ViewFn>(factory_window, kWindowClose)(factory_window, nullptr);
        }
    }
    game::show_window(p.window, true); // with every child: the rows hide what they do not use
    for (int r = 0; r < kRows; ++r) {
        Row& row = p.rows[r];
        row.typed.clear();
        game::set_edit_text(row.search, "");
        search_row(p, r);
        bool overflows = static_cast<int>(row.options.size()) > kSlots;
        game::show(row.search, overflows);
        game::show(row.search_tile, overflows);
    }
    refresh_choices(p);
    refresh_cancel(p);
    if (g_log) {
        logf("direct_immigration: opened for province %d: %u cultures, %u pop types",
             read<int>(read<uintptr_t>(p.view + kViewProvince) + game::kProvinceId),
             static_cast<unsigned>(p.rows[0].options.size()) - kPinnedCultures,
             static_cast<unsigned>(p.rows[2].options.size()));
    }
}

void __fastcall on_click(uintptr_t view, void*, uintptr_t button) {
    Panel& p = panel();
    if (view != p.view || !button) {
        return;
    }
    bool shown = game::window_shown(p.window);
    if (button == p.button) {
        if (shown) {
            close_window(view);
        } else if (own_province(view)) {
            open_window(p);
        }
        return;
    }
    if (!shown) {
        return;
    }
    if (button == p.close) {
        close_window(view);
        return;
    }
    if (button == p.cancel) {
        request(game::ctrl_held() ? Operation::kClearAll : Operation::kClear, Action::kAttract,
                Target::kAccepted, 0, shown_province(p));
        return;
    }
    for (int r = 0; r < kRows; ++r) {
        Row& row = p.rows[r];
        if (button == row.prev || button == row.next) {
            int last = page_count(row, pinned(r)) - 1;
            row.page = std::clamp(row.page + (button == row.next ? 1 : -1), 0, last);
            refresh_row(p, r);
            return;
        }
        for (int slot = 0; slot < kSlots; ++slot) {
            if (button == row.items[slot]) {
                if (const Option* option = option_at(p, r, slot)) {
                    choose(p, *option);
                }
                return;
            }
        }
    }
}

// --- Hooks --------------------------------------------------------------------------------------------

// After CProvinceView_Build.
void __stdcall after_build(uintptr_t view) {
    Panel& p = panel();
    p.view = 0;
    uintptr_t view_window = read<uintptr_t>(view + kViewWindow);
    uintptr_t header =
        view_window ? game::find(view_window, game::kFindSubWindow, "province_view_header") : 0;
    p.button = header ? game::find(header, game::kFindButton, "direct_immigration") : 0;
    if (!p.button) {
        logf("direct_immigration: no direct_immigration button in province_interface.gui; nothing to do");
        return;
    }
    p.window = game::find(view_window, game::kFindSubWindow, "direct_immigration_window");
    if (!p.window) {
        logf("direct_immigration: no direct_immigration_window in province_interface.gui; button hidden");
        game::enable(p.button, false);
        return;
    }
    game::init_glue(p.glue, view, &on_click);
    int missing = 0;
    auto button = [&](const std::string& name) {
        uintptr_t b = game::find(p.window, game::kFindButton, name);
        game::observe(b, &p.glue, true);
        missing += b ? 0 : 1;
        return b;
    };
    game::observe(p.button, &p.glue, true);
    p.close = button("close_button");
    p.cancel = button("cancel_button");
    p.count = game::find(p.window, game::kFindTextBox, "di_count");
    for (int r = 0; r < kRows; ++r) {
        Row& row = p.rows[r];
        row.options.clear();
        row.found.clear();
        row.typed.clear();
        row.page = 0;
        std::string number = std::to_string(r);
        row.prev = button("di_prev_" + number);
        row.next = button("di_next_" + number);
        row.search = game::find(p.window, game::kFindEditBox, "di_search_" + number);
        row.search_tile = game::find(p.window, game::kFindIcon, "di_search_tile_" + number);
        for (int slot = 0; slot < kSlots; ++slot) {
            char name[24];
            std::snprintf(name, sizeof(name), "di_item_%d_%02d", r, slot);
            row.items[slot] = button(name);
            if (slot >= pinned(r)) {
                std::snprintf(name, sizeof(name), "di_tile_%d_%02d", r, slot);
                row.tiles[slot] = game::find(p.window, game::kFindIcon, name);
            }
        }
    }
    hide_window(p);
    p.view = view;
    logf("direct_immigration: button and window found in province_interface.gui (%d buttons missing)",
         missing);
}

// At the end of CProvinceView_Show, which has just shown every child of the view.
void __stdcall after_show(uintptr_t view) {
    Panel& p = panel();
    if (view == p.view) {
        hide_window(p);
    }
}

// Once per frame while the view is shown.
void __stdcall after_frame(uintptr_t view) {
    Panel& p = panel();
    if (view != p.view) {
        return;
    }
    bool own = own_province(view);
    game::enable(p.button, own);
    game::set_frame(p.button, own && any_chosen(game::player_index(), shown_province(p)) ? 2 : 1);
    if (!game::window_shown(p.window)) {
        return;
    }
    if (focus_window_shown(view)) {
        hide_window(p); // the national focus button was clicked: its window takes over
    } else if (!own) {
        close_window(view); // lost while the window was open
    } else {
        hide_covered(view); // CProvinceView_Update shows province_statistics again
        read_searches(p);
        if (p.shown_version != version() || p.shown_limit != limit(game::player_index())) {
            refresh_choices(p);
        }
        refresh_cancel(p);
    }
}

// Each replaces a CALL of a stdcall (view) RET 4 function: the original, then ours with the same view.
#define SE_AFTER_VIEW_CALL(thunk, original, after)                                                           \
    __declspec(naked) void thunk(){                                                                          \
        __asm push dword ptr[esp + 4] __asm call original SE_SAVE_ALL __asm push dword                       \
            ptr[esp + SE_SAVED_ALL_BYTES + 4] __asm call after SE_RESTORE_ALL __asm ret 4}

SE_AFTER_VIEW_CALL(build_thunk, g_build, after_build)
SE_AFTER_VIEW_CALL(show_thunk, g_frame_update, after_show)
SE_AFTER_VIEW_CALL(frame_thunk, g_frame_update, after_frame)

#undef SE_AFTER_VIEW_CALL

// The tooltip text of `element` when it is one of ours, else empty.
std::string tooltip_text(const Panel& p, uintptr_t element) {
    auto text_of = [](const char* key) { return with_cost(game::localised(key), 1); };
    if (element == p.button) {
        return text_of(kButtonTooltipKey);
    }
    if (!game::window_shown(p.window)) {
        return {};
    }
    if (element == p.cancel) {
        return text_of(kRemoveTooltipKey) + "\n" + text_of(kRemoveAllTooltipKey);
    }
    if (element == p.count) {
        return text_of(kCountTooltipKey) + "\n" + text_of(kCostKey);
    }
    for (int r = 0; r < kRows; ++r) {
        if (element == p.rows[r].search || element == p.rows[r].search_tile) {
            return text_of(kSearchTooltipKey);
        }
        for (int slot = 0; slot < kSlots; ++slot) {
            if (element == p.rows[r].items[slot]) {
                const Option* option = option_at(p, r, slot);
                if (!option) {
                    return {};
                }
                if (chosen_now(p, *option)) {
                    return option->tooltip + "\n" + text_of(kChosenKey);
                }
                bool full = used(game::player_index()) >= limit(game::player_index());
                return option->tooltip + "\n" + text_of(full ? kFullKey : kCostKey);
            }
        }
    }
    return {};
}

// Replaces the CALLs of CProvinceView_OnTooltip.
uintptr_t __stdcall tooltip(uintptr_t view, uintptr_t ret, uintptr_t element) {
    using TooltipFn = uintptr_t(__stdcall*)(uintptr_t, uintptr_t, uintptr_t);
    uintptr_t result = reinterpret_cast<TooltipFn>(g_tooltip)(view, ret, element);
    const Panel& p = panel();
    if (element && view == p.view) {
        std::string text = tooltip_text(p, element);
        if (!text.empty()) {
            game::assign_string(ret + kTooltipText, text);
        }
    }
    return result;
}

// All or none: the window needs every one of them.
const struct Site {
    uint32_t call;
    uint32_t original;
    uintptr_t replacement;
} kSites[] = {
    {kBuildCalls[0], kBuild, reinterpret_cast<uintptr_t>(&build_thunk)},
    {kBuildCalls[1], kBuild, reinterpret_cast<uintptr_t>(&build_thunk)},
    {kFrameUpdateCallShow, kFrameUpdate, reinterpret_cast<uintptr_t>(&show_thunk)},
    {kFrameUpdateCallFrame, kFrameUpdate, reinterpret_cast<uintptr_t>(&frame_thunk)},
    {kTooltipCalls[0], kTooltip, reinterpret_cast<uintptr_t>(&tooltip)},
    {kTooltipCalls[1], kTooltip, reinterpret_cast<uintptr_t>(&tooltip)},
};

} // namespace

bool window_recognised() {
    for (const Site& site : kSites) {
        if (hooks::call_target(hooks::exe_va(site.call)) != hooks::exe_va(site.original)) {
            log_off("direct_immigration: site %08X not recognised, off", site.call);
            return false;
        }
    }
    return true;
}

bool hook_window(bool log) {
    g_log = log;
    g_build = hooks::exe_va(kBuild);
    g_frame_update = hooks::exe_va(kFrameUpdate);
    g_tooltip = hooks::exe_va(kTooltip);
    for (const Site& site : kSites) {
        if (!hooks::redirect_call(hooks::exe_va(site.call), hooks::exe_va(site.original), site.replacement)) {
            log_off("direct_immigration: site %08X could not be hooked", site.call);
            return false;
        }
    }
    return true;
}

} // namespace se::features::immigration
