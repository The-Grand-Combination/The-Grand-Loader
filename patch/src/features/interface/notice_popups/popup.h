#pragma once

#include <cstdint>
#include <string>

namespace cp::features::notice_popups {

// A message popup on screen (CMessageDialog, docs/re/systems/ui-console.md) and what we keep about it.
struct Popup {
    uintptr_t dialog = 0;
    double shown_ms = 0;
    std::string header;   // the game's text
    std::string written;  // that text with the seconds, as last shown; empty before the first time
    bool watched = false; // has our right click observer
    bool sized = false;   // has been given the height of all of them
};

constexpr uint32_t kDialogMessageType = 0x8C;
constexpr uint32_t kMessageTypeWindow = 0x30;
constexpr uint32_t kDefaultPopup = 0;
constexpr uint32_t kCombatStartPopup = 4;

// Those a DefaultPopup may have; the game shows the ones the message needs.
constexpr const char* kButtons[] = {"CenterOK", "AgreeButton", "DeclineButton"};

} // namespace cp::features::notice_popups
