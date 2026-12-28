#pragma once

#include <cstdint>

#include "features/multiplayer/build_manifest.h"

namespace cp::features {

// The plugin files and settings of this machine that every machine of a game must share. Computed on first
// use, after every plugin is loaded.
const Manifest& build_manifest();

// One number for the plugin files and settings of this machine, which build_checksum adds to the game's
// file checksum: every machine of a game must run the same DLLs with the same settings, and the game's
// checksum covers only its data files. The hash of build_manifest(), logged on first use with the files it covers.
uint32_t build_fingerprint();

}  // namespace cp::features
