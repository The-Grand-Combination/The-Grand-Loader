#include "features/interface/notice_popups/one_size.h"

#include <algorithm>
#include <cstdint>
#include <iterator>
#include <string>
#include <vector>

#include "features/interface/notice_popups/cut_text.h"
#include "features/interface/notice_popups/window.h"

// A DefaultPopup is as high as its text. When the .gui files have a positionType `cp_message_popup_size`, its
// y is the height of all of them: the background is set to it and the buttons moved to its bottom with the
// calls of MessagePopup_Show (0x0054CC30), and the longest text is cut until all of it fits. The y of
// `cp_message_popup_text`, if there is one, is the top of the first line under the banner.

namespace cp::features::notice_popups {

namespace {

using game::read32;

constexpr const char* kSizeName = "cp_message_popup_size";
constexpr const char* kTextName = "cp_message_popup_text";
constexpr const char* kLines[] = {"Line1", "Line2", "Line3", "Line4", "Line5", "Line6"};
constexpr size_t kMaxLine = 8192;

constexpr int kButtonFromBottom = 59; // pixels, from the window's end to a button's top
constexpr int kTextFromBottom = 52;   // to the end of the text: a button's picture starts 8 below its top
constexpr int kLineGap = 3;

constexpr uint32_t kWindowShown = 0x67; // u8
constexpr uint32_t kBackgroundSprite = 0x94;
constexpr uint32_t kTextSpriteX = 0x188; // int, y after it

// Vtable slots.
constexpr uint32_t kSpriteSetSize = 0x100;        // thiscall (packed size)
constexpr uint32_t kButtonPosition = 0x3C;        // thiscall (i16 out[2])
constexpr uint32_t kButtonSetPosition = 0xC8;     // thiscall (packed position)
constexpr uint32_t kTextSpriteSetPosition = 0xCC; // thiscall (const int[2])

struct Line {
    uintptr_t box;
    std::string text;
    int x;
    int y;
    int height;
};

std::vector<Line> lines_of(uintptr_t window) {
    std::vector<Line> lines;
    for (const char* name : kLines) {
        uintptr_t box = find_text_box(window, name);
        std::string text = box ? text_of(box, kMaxLine) : std::string();
        if (!text.empty()) {
            uintptr_t at = read32(box + kTextBoxSprite) + kTextSpriteX;
            lines.push_back({box, text, static_cast<int>(read32(at)), static_cast<int>(read32(at + 4)),
                             text_height(box)});
        }
    }
    return lines;
}

void move_line(const Line& line, int y) {
    uintptr_t sprite = read32(line.box + kTextBoxSprite);
    int at[2] = {line.x, y};
    vt<void(__thiscall*)(uintptr_t, const int*)>(sprite, kTextSpriteSetPosition)(sprite, at);
}

// The most of the line's text that is at most `height` pixels high.
void shorten(Line& line, int height) {
    size_t fits = 0;
    size_t too_long = line.text.size();
    while (too_long - fits > 1) {
        size_t middle = fits + (too_long - fits) / 2;
        set_text(line.box, cut_text(line.text, middle));
        (text_height(line.box) <= height ? fits : too_long) = middle;
    }
    set_text(line.box, cut_text(line.text, fits));
    line.height = text_height(line.box);
}

// Puts the lines under the banner from `top` down (0 = where the game put them), and cuts the longest text
// when the last one ends below `bottom`. The first line is the banner's and stays.
void fit_lines(uintptr_t window, int top, int bottom) {
    std::vector<Line> lines = lines_of(window);
    if (lines.size() < 2) {
        return;
    }
    std::vector<int> gaps(lines.size(), 0); // above each line; none above the first under the banner
    for (size_t i = 2; i < lines.size(); ++i) {
        gaps[i] = top > 0 ? kLineGap : lines[i].y - lines[i - 1].y - lines[i - 1].height;
    }
    int y = top > 0 ? top : lines[1].y;
    int end = y;
    for (size_t i = 1; i < lines.size(); ++i) {
        end += gaps[i] + lines[i].height;
    }
    if (end > bottom) {
        auto longest = std::max_element(lines.begin() + 1, lines.end(),
                                        [](const Line& a, const Line& b) { return a.height < b.height; });
        shorten(*longest, longest->height - (end - bottom));
    }
    for (size_t i = 1; i < lines.size(); ++i) {
        y += gaps[i];
        move_line(lines[i], y);
        y += lines[i].height;
    }
}

void standardize(const Popup& popup) {
    uintptr_t type = read32(popup.dialog + kDialogMessageType);
    int height = gui_y(kSizeName);
    uintptr_t window = window_of(popup.dialog);
    uintptr_t background = read32(window + kWindowBackground);
    if (height <= 0 || !background || !type || read32(type + kMessageTypeWindow) != kDefaultPopup) {
        return;
    }
    fit_lines(window, gui_y(kTextName), height - kTextFromBottom);
    using SetFn = void(__thiscall*)(uintptr_t, uint32_t);
    uintptr_t sprite = read32(background + kBackgroundSprite);
    vt<SetFn>(sprite, kSpriteSetSize)(sprite, packed(window_size(window).width, height));
    for (const char* name : kButtons) {
        if (uintptr_t button = find_button(window, name)) {
            int16_t at[2] = {};
            vt<void*(__thiscall*)(uintptr_t, int16_t*)>(button, kButtonPosition)(button, at);
            vt<SetFn>(button, kButtonSetPosition)(button, packed(at[0], height - kButtonFromBottom));
        }
    }
}

} // namespace

// Once a popup is shown: MessagePopup_Show has set its texts and size by then.
void give_one_size(std::vector<Popup>& popups) {
    for (Popup& popup : popups) {
        uintptr_t window = popup.sized ? 0 : window_of(popup.dialog);
        if (window && game::read8(window + kWindowShown)) {
            standardize(popup);
            popup.sized = true;
        }
    }
}

} // namespace cp::features::notice_popups
