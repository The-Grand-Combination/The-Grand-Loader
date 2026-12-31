#pragma once

#include "config.h"

namespace cp::features {

// mod_message_settings: the message settings a mod ships (interface/messagetypes.txt) replace the player's
// saved ones once for each version of them.
void install_mod_message_settings(const Config& config);

} // namespace cp::features
