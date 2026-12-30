#pragma once

#include <cstdint>
#include <string>

namespace cp::features::notice_popups {

// A message popup on screen (CMessageDialog, docs/re/systems/ui-console.md) and what we keep about it.
struct Popup {
    uintptr_t dialog = 0;
    double shown_ms = 0;
    std::string header;    // the game's text
    std::string written;   // that text with the seconds, as last shown; empty before the first time
    bool watched = false;  // has our right click observer
    uint32_t placed = 0;   // order in which it was put in the corner, from 1; 0 = not yet
    uint32_t position = 0; // the window's, once placed: another one means it was dragged
    int place = 0;         // 0 = the corner, 1 = above it
    bool hidden = false;   // under a newer one
    uint32_t buttons = 0;  // bit i: kButtons[i] was visible when it was hidden
};

constexpr uint32_t kDialogMessageType = 0x8C;
constexpr uint32_t kMessageTypeWindow = 0x30;
constexpr uint32_t kDefaultPopup = 0;
constexpr uint32_t kCombatStartPopup = 4;

// Those a DefaultPopup may have; the game shows the ones the message needs.
constexpr const char* kButtons[] = {"CenterOK", "AgreeButton", "DeclineButton"};

} // namespace cp::features::notice_popups
