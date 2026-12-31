#pragma once

#include <vector>

#include "features/interface/notice_popups/popup.h"

namespace cp::features::notice_popups {

// Gives each DefaultPopup that has just opened the height all of them have, when the .gui files set one;
// others stay as they are. Every frame, with popups the game has not deleted.
void give_one_size(std::vector<Popup>& popups);

} // namespace cp::features::notice_popups
