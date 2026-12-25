#pragma once

#include <cstddef>

namespace tgl {

// Appends `suffix` to the version string the game shows in the main-menu corner ("V2 v3.04 (XXXX)").
// Returns false when the expected code is not at the documented site (different build).
bool patch_version_label(void* exe_base, size_t exe_size, const char* suffix);

}  // namespace tgl
