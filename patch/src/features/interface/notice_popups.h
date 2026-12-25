#pragma once

#include "config.h"

namespace cp::features {

// notice_popup_seconds: the message popups (diplomacy between countries, events and decisions of other
// countries, battles that start) close by themselves after this many seconds of unpaused game.
void install_notice_popups(const Config& config);

}  // namespace cp::features
