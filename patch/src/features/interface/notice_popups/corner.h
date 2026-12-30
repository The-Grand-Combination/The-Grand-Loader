#pragma once

#include <vector>

#include "features/interface/notice_popups/popup.h"

namespace cp::features::notice_popups {

// Puts the popups that just opened in the lower left corner and shows the newest at each place. Every frame,
// with popups the game has not deleted.
void arrange_in_corner(std::vector<Popup>& popups);

} // namespace cp::features::notice_popups
