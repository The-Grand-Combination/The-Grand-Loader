#pragma once

#include <cstdint>

#include "config.h"

namespace cp::features {

// build_checksum: the game's file checksum (the four letters of the main menu and of the multiplayer
// lobby) also covers the plugin files and their settings, so a player whose Performance Patch or Script
// Extender differs from the host's is refused as "Other Version", like one with other game files.
void install_build_checksum(const Config& config);

// How much the game itself moved the sum since the data was loaded: 0 until a game is left for the main menu,
// one more each time. Machines with different values refuse each other until they restart.
int32_t checksum_drift();

}  // namespace cp::features
