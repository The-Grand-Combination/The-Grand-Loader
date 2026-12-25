#include "features/interface/notice_popups.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "game/string.h"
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
// one that has had its time is marked closed, as its OK button does (0x0042D0E0), without the button's handler
// (the "go to", which moves the camera). The game removes it in the same call.
// The seconds left are shown after the text of the window's `Header` ("The Foreign Ministry reports (23)"),
// which the game writes once, when the popup opens. Never touched, because they wait for an answer: event windows (CEventWindow) and the offers of
// other countries (CDiplomacyDialog). Display only: no command is sent and nothing of the simulation changes.

namespace cp::features {

namespace {

using game::read32;

constexpr uint32_t kCallSiteRva = 0x2550F6;  // CALL GuiOwner_UpdateDialogs in CInGameIdler_Update
constexpr uint32_t kUpdateRva = 0x2481D0;
constexpr uint32_t kMessageDialogVtables[] = {
    0x9F3264,  // CMessageDialog<CCountry>
    0x9FC14C,  // <CInGameIdler>
    0x9FDD94,  // <CMessageHandler>
    0x9FFDCC,  // <CEU3Idler>
    0xA024C4,  // <CProvince>
    0xA1236C,  // <CCancelMissionCommand>
    0xA332AC,  // <CExecuteDecisionCommand>
    0xA333FC,  // <CSelectEventOptionCommand>
    0xA35134,  // <CWar>
};

constexpr uint32_t kOwnerDialogs = 0x60;  // first node: {dialog, previous, next}
constexpr uint32_t kNodeNext = 0x08;
constexpr uint32_t kDialogClosed = 0x64;   // u8
constexpr uint32_t kDialogMessageType = 0x8C;
constexpr uint32_t kMessageTypeWindow = 0x30;
constexpr uint32_t kDefaultPopup = 0;
constexpr uint32_t kCombatStartPopup = 4;
constexpr uint32_t kIdlerIsPaused = 0x158;  // vtable slot: bool thiscall ()

constexpr uint32_t kDialogWindow = 0x04;
constexpr uint32_t kFindTextBox = 0x3C;  // window vtable slot: thiscall (const std::string* name) -> it or 0
constexpr uint32_t kTextBoxString = 0xDC;
constexpr uint32_t kTextBoxSprite = 0xA0;
constexpr uint32_t kStringAssignRva = 0x8ED0;    // thiscall (std::string*; const std::string*, pos, count)
constexpr uint32_t kSpriteSetTextRva = 0x65ECC0;  // ESI = sprite, (const std::string*, 0), RET 8
constexpr size_t kMaxHeader = 512;

constexpr double kLongestFrameMs = 1000.0;  // a freeze (autosave, loading) does not use up a popup's time
constexpr int kMaxSeconds = 3600;

struct Popup {
    uintptr_t dialog;
    double shown_ms;
    std::string header;   // the game's text
    std::string written;  // that text with the seconds, as last shown; empty before the first time
};

uintptr_t g_update = 0;
uintptr_t g_string_assign = 0;
uintptr_t g_sprite_set_text = 0;
double g_lifetime_ms = 0;
int64_t g_last_frame = 0;
std::vector<Popup> g_popups;  // those of the list; main thread only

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

template <typename F>
void for_each_notice(uintptr_t owner, F&& f) {
    for (uintptr_t node = read32(owner + kOwnerDialogs); node; node = read32(node + kNodeNext)) {
        uintptr_t dialog = read32(node);
        if (dialog && is_notice(dialog)) {
            f(dialog);
        }
    }
}

bool is_paused(uintptr_t idler) {
    using PausedFn = bool(__thiscall*)(uintptr_t);
    return reinterpret_cast<PausedFn>(read32(read32(idler) + kIdlerIsPaused))(idler);
}

void set_text(uintptr_t textbox, const std::string& text) {
    game::GameString value(text);
    using AssignFn = void(__thiscall*)(uintptr_t, const game::GameString*, size_t, size_t);
    reinterpret_cast<AssignFn>(g_string_assign)(textbox + kTextBoxString, &value, 0, SIZE_MAX);
    uintptr_t sprite = read32(textbox + kTextBoxSprite);
    const game::GameString* argument = &value;
    __asm {
        push esi
        mov esi, sprite
        push 0
        push argument
        call g_sprite_set_text
        pop esi
    }
}

// Rewrites the header only when the number changes.
void show_seconds_left(Popup& popup) {
    int left = static_cast<int>(std::ceil((g_lifetime_ms - popup.shown_ms) / 1000.0));
    std::string suffix = " (" + std::to_string(left) + ")";
    if (!popup.written.empty() && popup.written == popup.header + suffix) {
        return;
    }
    uintptr_t window = read32(popup.dialog + kDialogWindow);
    game::GameString name = game::view_of("Header");
    using FindFn = uintptr_t(__thiscall*)(uintptr_t, const game::GameString*);
    uintptr_t textbox =
        window ? reinterpret_cast<FindFn>(read32(read32(window) + kFindTextBox))(window, &name) : 0;
    if (!textbox) {
        return;
    }
    std::string current = game::string_at(textbox + kTextBoxString, kMaxHeader);
    if (popup.written.empty() || current != popup.written) {
        popup.header = current;  // first time, or the game wrote it again
    }
    popup.written = popup.header + suffix;
    set_text(textbox, popup.written);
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
        popups.push_back(known != g_popups.end() ? *known : Popup{dialog, 0.0, {}, {}});
    });
    g_popups.swap(popups);
}

void __stdcall update_dialogs(uintptr_t idler, uintptr_t argument) {
    // One closed outside this call would be gone from the list: forget it before touching it.
    remember_popups(idler);
    age_popups(idler);
    reinterpret_cast<void(__thiscall*)(uintptr_t, uintptr_t)>(g_update)(idler, argument);
    remember_popups(idler);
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

}  // namespace

void install_notice_popups(const Config& config) {
    int seconds = std::min(config.notice_popup_seconds, kMaxSeconds);
    if (seconds <= 0) {
        logf("notice_popup_seconds: disabled");
        return;
    }
    g_lifetime_ms = seconds * 1000.0;
    g_update = hooks::exe_addr(kUpdateRva);
    g_string_assign = hooks::exe_addr(kStringAssignRva);
    g_sprite_set_text = hooks::exe_addr(kSpriteSetTextRva);
    if (!hooks::redirect_call(hooks::exe_addr(kCallSiteRva), g_update,
                              reinterpret_cast<uintptr_t>(&update_thunk))) {
        log_off("notice_popup_seconds: site %08X not recognised, off", hooks::listing_va(kCallSiteRva));
        return;
    }
    logf("notice_popup_seconds: active, message popups close after %d seconds of unpaused game", seconds);
}

}  // namespace cp::features
