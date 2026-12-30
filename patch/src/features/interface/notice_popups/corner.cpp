#include "features/interface/notice_popups/corner.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <iterator>

#include "features/interface/notice_popups/one_size.h"
#include "features/interface/notice_popups/window.h"

// MessagePopup_Show (0x0054CC30) sizes a popup's background to the text, then spreads the popups from the
// middle of the screen (0x0054F12D: 10 more pixels right and down each time) with dialog slot 0x24, thiscall
// (x, y), RET 8. It sends the window behind all others (window slot 0xB0, 0x009E3070), a CombatStartPopup in
// front of them (0x2C).
//
// Once a popup is shown, we make those calls again: it goes to the lower left corner and behind every other
// window, so behind the province window, which has that corner too. The older popups are then sent behind it,
// so that the newest is on top of them. Done once for each popup: one the player drags stays where it is put.
//
// There are two places, one above the other; more popups lie on top of these. The background lets what is
// behind show through, so at each place only the newest is drawn (window slots 0x20 show and 0x24 hide,
// 0x009E4450 and 0x009E4030); the buttons of the others are hidden too, or ENTER would press them.

namespace cp::features::notice_popups {

namespace {

using game::read32;

constexpr int kPlaces = 2;        // popups seen at once
constexpr int kCornerMargin = 10; // pixels; the banner sticks out 7 at the left
constexpr int kShadow = 21;       // of a window's height, not counted between two of them
constexpr int kTopMargin = 110;   // the top bar

constexpr uint32_t kWindowShown = 0x67; // u8
constexpr uint32_t kWindowGui = 0x90;
constexpr uint32_t kGuiScreenHeight = 0x6B9C0;
constexpr uint32_t kWindowPosition = 0x250; // packed
constexpr uint32_t kElementVisible = 0x4F;  // u8

// Vtable slots.
constexpr uint32_t kDialogSetPosition = 0x24; // thiscall (int x, int y)
constexpr uint32_t kWindowShow = 0x20;        // thiscall (); the window's elements keep their state
constexpr uint32_t kWindowHide = 0x24;
constexpr uint32_t kWindowToBack = 0xB0; // thiscall ()
constexpr uint32_t kButtonShow = 0x34;
constexpr uint32_t kButtonHide = 0x38;

uint32_t g_placed = 0; // popups put in the corner so far

bool in_corner(const Popup& popup) {
    return popup.placed && read32(window_of(popup.dialog) + kWindowPosition) == popup.position;
}

int popups_at(const std::vector<Popup>& popups, int place) {
    return static_cast<int>(std::count_if(popups.begin(), popups.end(),
                                          [&](const Popup& p) { return in_corner(p) && p.place == place; }));
}

// The y of a popup at a place: the corner is 0, the next ones are above it.
int top_of(const Popup& popup, int place) {
    uintptr_t window = window_of(popup.dialog);
    int screen = static_cast<int>(read32(read32(window + kWindowGui) + kGuiScreenHeight));
    int height = window_size(window).height;
    return screen - kCornerMargin - height - place * (height - kShadow);
}

// The corner always has room.
bool has_room(const Popup& popup, int place) {
    return place == 0 || top_of(popup, place) >= kTopMargin;
}

void put_at(Popup& popup, int place) {
    vt<void(__thiscall*)(uintptr_t, int, int)>(popup.dialog, kDialogSetPosition)(
        popup.dialog, kCornerMargin, std::max(0, top_of(popup, place)));
    popup.place = place;
    popup.position = read32(window_of(popup.dialog) + kWindowPosition);
}

// The place with the fewest, the lower one first.
int free_place(const std::vector<Popup>& popups, const Popup& popup) {
    int best = 0;
    for (int place = 1; place < kPlaces && has_room(popup, place); ++place) {
        if (popups_at(popups, place) < popups_at(popups, best)) {
            best = place;
        }
    }
    return best;
}

// Each goes behind the ones before it: the newest first.
void order_windows(const std::vector<Popup>& popups) {
    std::vector<const Popup*> order;
    for (const Popup& popup : popups) {
        if (popup.placed) {
            order.push_back(&popup);
        }
    }
    std::sort(order.begin(), order.end(),
              [](const Popup* a, const Popup* b) { return a->placed > b->placed; });
    for (const Popup* popup : order) {
        call(window_of(popup->dialog), kWindowToBack);
    }
}

void place_new_popups(std::vector<Popup>& popups) {
    bool any = false;
    for (Popup& popup : popups) {
        uintptr_t window = window_of(popup.dialog);
        if (!popup.placed && window && game::read8(window + kWindowShown)) {
            standardize(popup);
            int place = free_place(popups, popup);
            popup.placed = ++g_placed;
            put_at(popup, place);
            any = true;
        }
    }
    if (any) {
        order_windows(popups);
    }
}

// A place left empty takes the oldest popup of one that has several.
void fill_places(std::vector<Popup>& popups) {
    for (int place = 0; place < kPlaces; ++place) {
        if (popups_at(popups, place) > 0) {
            continue;
        }
        Popup* oldest = nullptr;
        for (Popup& popup : popups) {
            if (in_corner(popup) && popups_at(popups, popup.place) > 1 && has_room(popup, place) &&
                (!oldest || popup.placed < oldest->placed)) {
                oldest = &popup;
            }
        }
        if (oldest) {
            put_at(*oldest, place);
        }
    }
}

void set_hidden(Popup& popup, bool hidden) {
    if (popup.hidden == hidden) {
        return;
    }
    popup.hidden = hidden;
    uintptr_t window = window_of(popup.dialog);
    call(window, hidden ? kWindowHide : kWindowShow);
    for (size_t i = 0; i < std::size(kButtons); ++i) {
        uintptr_t button = find_button(window, kButtons[i]);
        uint32_t bit = 1u << i;
        if (hidden && button && game::read8(button + kElementVisible)) {
            popup.buttons |= bit;
            call(button, kButtonHide);
        } else if (!hidden && button && (popup.buttons & bit)) {
            call(button, kButtonShow);
        }
    }
    if (!hidden) {
        popup.buttons = 0;
    }
}

// Of the popups at a place, only the newest is seen.
void show_newest(std::vector<Popup>& popups) {
    const Popup* newest[kPlaces] = {};
    for (const Popup& popup : popups) {
        if (in_corner(popup) && (!newest[popup.place] || popup.placed > newest[popup.place]->placed)) {
            newest[popup.place] = &popup;
        }
    }
    for (Popup& popup : popups) {
        if (popup.placed) {
            set_hidden(popup, in_corner(popup) && &popup != newest[popup.place]);
        }
    }
}

} // namespace

void arrange_in_corner(std::vector<Popup>& popups) {
    place_new_popups(popups);
    fill_places(popups);
    show_newest(popups);
}

} // namespace cp::features::notice_popups
