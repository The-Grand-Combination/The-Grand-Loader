#pragma once

#include <cstdint>

namespace cp::features {

// One number for the plugin files and settings of this machine, which build_checksum adds to the game's
// file checksum: every machine of a game must run the same DLLs with the same settings, and the game's
// checksum covers only its data files. Computed on first use (after every plugin is loaded) and logged
// with the files it covers.
uint32_t build_fingerprint();

}  // namespace cp::features
