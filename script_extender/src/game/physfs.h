#pragma once

#include <string>
#include <vector>

// Files as the game sees them: PhysFS paths, whose root is the game folder with the mods' over it.

namespace se::game {

// The picture `folder` + `name` ("/flags/extra/", "USA/USA_51") as the game finds one: in the mod's gfx
// folder, then in the game's; .dds before .tga. Empty when there is none.
std::string find_picture(const char* folder, const std::string& name);

// The whole file at `path`; empty on failure.
std::vector<char> read_physfs(const std::string& path);

} // namespace se::game
