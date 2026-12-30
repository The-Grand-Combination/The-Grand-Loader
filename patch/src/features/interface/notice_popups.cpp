#include "features/interface/notice_popups.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "features/interface/notice_popups/corner.h"
#include "features/interface/notice_popups/popup.h"
#include "features/interface/notice_popups/window.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"
#include "util/clock.h"

// v2game.exe 3.04: GuiOwner_UpdateDialogs (0x006481D0, ECX = gui owner, one stack argument, RET 4), called
// by CInGameIdler_Update at 0x006550F6 every frame, asks each dialog of the list at owner+0x60 whether it
// stays (vtable slot 1: valid and not closed, dialog+0x64) and deletes those that do not.
//
// A message (interface/messagetypes.txt, `popup = yes`) is shown in a CMessageDialog<T>, one class per T =
// who sends it: CCountry, CWar, CProvince, CSelectEventOptionCommand (another country's event), ... Its
// message type is at dialog+0x8C, and type+0x30 says which window: 0 DefaultPopup, 1-3 the results of a
// battle or an election, 4 CombatStartPopup. 0 and 4 are the ones with the dark background.
//
// Before the call, each of those dialogs gets the time since the last frame, unless the game is paused, and
// one that has had its time is marked closed, as its OK button does (0x0042D0E0), without the button's
// handler (the "go to", which moves the camera). The game removes it in the same call. The seconds left are
// shown after the text of the window's `Header` ("The Foreign Ministry reports (23)"), which the game writes
// once, when the popup opens. Never touched, because they wait for an answer: event windows (CEventWindow)
// and the offers of other countries (CDiplomacyDialog).
//
// A right click on the background closes a popup the same way. The game tells a button's observers of it
// (0x009EE5D0): ours is a CButtonObserverGlue with only the handler at +0x24, thiscall (button), added to the
// background button of each popup. It stays valid for good: the game deletes a button without touching them.
//
// notice_popup_corner places the same popups: notice_popups/corner.cpp, and one_size.cpp for their height.
//
// Display only: no command is sent and nothing of the simulation changes.

namespace cp::features {

namespace {

using namespace notice_popups;
using game::read32;

constexpr uint32_t kCallSiteRva = 0x2550F6; // CALL GuiOwner_UpdateDialogs in CInGameIdler_Update
constexpr uint32_t kUpdateRva = 0x2481D0;
constexpr uint32_t kMessageDialogVtables[] = {
    0x9F3264, // CMessageDialog<CCountry>
    0x9FC14C, // <CInGameIdler>
    0x9FDD94, // <CMessageHandler>
    0x9FFDCC, // <CEU3Idler>
    0xA024C4, // <CProvince>
    0xA1236C, // <CCancelMissionCommand>
    0xA332AC, // <CExecuteDecisionCommand>
    0xA333FC, // <CSelectEventOptionCommand>
    0xA35134, // <CWar>
};

constexpr uint32_t kOwnerDialogs = 0x60; // first node: {dialog, previous, next}
constexpr uint32_t kNodeNext = 0x08;
constexpr uint32_t kDialogClosed = 0x64;   // u8
constexpr uint32_t kIdlerIsPaused = 0x158; // vtable slot: bool thiscall ()

constexpr size_t kMaxHeader = 512;

constexpr double kLongestFrameMs = 1000.0; // a freeze (autosave, loading) does not use up a popup's time
constexpr int kMaxSeconds = 3600;

constexpr uint32_t kGlueVtableRva = 0xA086E0; // CButtonObserverGlue<CEU3Dialog>
constexpr uint32_t kButtonObservers = 0x54;
constexpr uint32_t kObserversAdd = 0x04; // vtable slot: thiscall (observer)

struct Glue {
    uintptr_t vtable = 0;
    uintptr_t owner = 0;
    uintptr_t handlers[9] = {};
};
static_assert(sizeof(Glue) == 0x2C, "glue");
constexpr int kGlueRightClick = 7; // +0x24

uintptr_t g_update = 0;
double g_lifetime_ms = 0; // 0 = they stay
bool g_corner = false;
Glue g_glue; // one for every popup
int64_t g_last_frame = 0;
std::vector<Popup> g_popups; // those of the list; main thread only

bool is_notice(uintptr_t dialog) {
    uintptr_t vtable = read32(dialog);
    if (std::none_of(std::begin(kMessageDialogVtables), std::end(kMessageDialogVtables),
                     [&](uint32_t rva) { return vtable == hooks::exe_addr(rva); })) {
        return false;
    }
    uintptr_t type = read32(dialog + kDialogMessageType);
    uint32_t window = type ? read32(type + kMessageTypeWindow) : kDefaultPopup;
    return window == kDefaultPopup || window == kCombatStartPopup;
}

template <typename F> void for_each_notice(uintptr_t owner, F&& f) {
    for (uintptr_t node = read32(owner + kOwnerDialogs); node; node = read32(node + kNodeNext)) {
        uintptr_t dialog = read32(node);
        if (dialog && is_notice(dialog)) {
            f(dialog);
        }
    }
}

bool is_paused(uintptr_t idler) {
    return vt<bool(__thiscall*)(uintptr_t)>(idler, kIdlerIsPaused)(idler);
}

// Rewrites the header only when the number changes.
void show_seconds_left(Popup& popup) {
    int left = static_cast<int>(std::ceil((g_lifetime_ms - popup.shown_ms) / 1000.0));
    std::string suffix = " (" + std::to_string(left) + ")";
    if (!popup.written.empty() && popup.written == popup.header + suffix) {
        return;
    }
    uintptr_t window = window_of(popup.dialog);
    uintptr_t textbox = window ? find_text_box(window, "Header") : 0;
    if (!textbox) {
        return;
    }
    std::string current = text_of(textbox, kMaxHeader);
    if (popup.written.empty() || current != popup.written) {
        popup.header = current; // first time, or the game wrote it again
    }
    popup.written = popup.header + suffix;
    set_text(textbox, popup.written);
}

// Only marks it: the game removes the popup in its next GuiOwner_UpdateDialogs.
void __fastcall on_right_click(uintptr_t, void*, uintptr_t button) {
    for (const Popup& popup : g_popups) {
        uintptr_t window = window_of(popup.dialog);
        if (window && read32(window + kWindowBackground) == button) {
            *reinterpret_cast<uint8_t*>(popup.dialog + kDialogClosed) = 1;
        }
    }
}

void watch_right_clicks() {
    for (Popup& popup : g_popups) {
        uintptr_t window = popup.watched ? 0 : window_of(popup.dialog);
        uintptr_t background = window ? read32(window + kWindowBackground) : 0;
        if (background) {
            uintptr_t observers = background + kButtonObservers;
            vt<void(__thiscall*)(uintptr_t, Glue*)>(observers, kObserversAdd)(observers, &g_glue);
            popup.watched = true;
        }
    }
}

void age_popups(uintptr_t idler) {
    int64_t now = util::qpc();
    double elapsed = g_last_frame ? std::min(util::qpc_ms(now - g_last_frame), kLongestFrameMs) : 0.0;
    g_last_frame = now;
    if (is_paused(idler)) {
        elapsed = 0.0;
    }
    for (Popup& popup : g_popups) {
        popup.shown_ms += elapsed;
        if (popup.shown_ms >= g_lifetime_ms) {
            *reinterpret_cast<uint8_t*>(popup.dialog + kDialogClosed) = 1;
        } else {
            show_seconds_left(popup);
        }
    }
}

// The popups on screen now, with the time each has had. Run right after the game deletes dialogs, so that
// g_popups never holds a deleted one and a new one at the same address starts from zero.
void remember_popups(uintptr_t idler) {
    std::vector<Popup> popups;
    for_each_notice(idler, [&](uintptr_t dialog) {
        auto known = std::find_if(g_popups.begin(), g_popups.end(),
                                  [&](const Popup& p) { return p.dialog == dialog; });
        popups.push_back(known != g_popups.end() ? *known : Popup());
        popups.back().dialog = dialog;
    });
    g_popups.swap(popups);
}

void __stdcall update_dialogs(uintptr_t idler, uintptr_t argument) {
    // One closed outside this call would be gone from the list: forget it before touching it.
    remember_popups(idler);
    if (g_lifetime_ms > 0) {
        age_popups(idler);
    }
    reinterpret_cast<void(__thiscall*)(uintptr_t, uintptr_t)>(g_update)(idler, argument);
    remember_popups(idler);
    watch_right_clicks();
    if (g_corner) {
        arrange_in_corner(g_popups);
    }
}

// In place of the CALL: ECX = idler, one stack argument, which the function removes.
__declspec(naked) void update_thunk() {
    __asm {
        CP_SAVE_ALL
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 4]
        push ecx
        call update_dialogs
        CP_RESTORE_ALL
        ret 4
    }
}

} // namespace

void install_notice_popups(const Config& config) {
    int seconds = std::clamp(config.notice_popup_seconds, 0, kMaxSeconds);
    if (seconds == 0) {
        logf("notice_popup_seconds: disabled");
    }
    if (!config.notice_popup_corner) {
        logf("notice_popup_corner: disabled");
    }
    if (seconds == 0 && !config.notice_popup_corner) {
        return;
    }
    g_lifetime_ms = seconds * 1000.0;
    g_corner = config.notice_popup_corner;
    g_glue.vtable = hooks::exe_addr(kGlueVtableRva);
    g_glue.handlers[kGlueRightClick] = reinterpret_cast<uintptr_t>(&on_right_click);
    g_update = hooks::exe_addr(kUpdateRva);
    if (!hooks::redirect_call(hooks::exe_addr(kCallSiteRva), g_update,
                              reinterpret_cast<uintptr_t>(&update_thunk))) {
        for (const char* key :
             {seconds > 0 ? "notice_popup_seconds" : nullptr, g_corner ? "notice_popup_corner" : nullptr}) {
            if (key) {
                log_off("%s: site %08X not recognised, off", key, hooks::listing_va(kCallSiteRva));
            }
        }
        return;
    }
    if (seconds > 0) {
        logf("notice_popup_seconds: active, message popups close after %d seconds of unpaused game", seconds);
    }
    if (g_corner) {
        logf("notice_popup_corner: active, message popups open in the lower left corner, behind the windows");
    }
}

} // namespace cp::features
