#pragma once

#include <string>
#include <string_view>

// Features of the Script Extender that a ticked mod turns on. Here because both plugins need the answer: the
// Script Extender to install the feature, the Performance Patch for the lobby checksum.

namespace tgl {

// Whether a -mod= of the command line asks for the treaty system: its .mod has `script_extender = "treaty"`, or
// its folder has the treaty lists of a mod, common/se_partitions.txt or common/ai_interests.txt (the Script
// Extender's own folder, which holds the default ones, does not count). File reads only: safe in DllMain.
bool treaty_requested(const std::wstring& game_dir, std::wstring_view command_line);

} // namespace tgl
