#pragma once

#include "config.h"

namespace cp::features {

// `large_address_aware`: gives v2game.exe the Large Address Aware flag when it lacks it, for the next start.
// Runs before the check of the exe's version: it needs no address of the game.
void install_large_address(const Config& config);

}  // namespace cp::features
