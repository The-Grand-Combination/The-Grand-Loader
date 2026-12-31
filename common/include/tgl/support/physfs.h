#pragma once

#include <string>
#include <string_view>
#include <vector>

// Files as the game sees them, through the exe's PhysFS exports. The root is the game folder with the mods'
// and the user folder's files over it, so a path found here cannot always be opened from the disk.

namespace tgl {

// The whole file at `path`; empty on failure.
std::vector<char> read_physfs(const std::string& path);

// In the user folder (the mod's user_dir), where the game writes its settings. False on failure.
bool write_physfs(const std::string& path, std::string_view data);
bool delete_physfs(const std::string& path);

} // namespace tgl
