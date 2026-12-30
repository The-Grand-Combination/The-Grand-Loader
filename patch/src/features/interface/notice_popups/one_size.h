#pragma once

#include "features/interface/notice_popups/popup.h"

namespace cp::features::notice_popups {

// Gives a DefaultPopup the height all of them have, when the .gui files set one; others stay as they are.
void standardize(const Popup& popup);

} // namespace cp::features::notice_popups
