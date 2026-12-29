#pragma once

#include "config.h"

namespace se::features {

// Claimed land: a colonial level below the protectorate, written `colonial = 3` in the history files.
void install_claimed_land(const Config& config);

} // namespace se::features
