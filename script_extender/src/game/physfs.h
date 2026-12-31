#pragma once

#include <string>

#include "tgl/support/physfs.h"

// Files as the game sees them: PhysFS paths, whose root is the game folder with the mods' over it.

namespace se::game {

// The picture `folder` + `name` ("/flags/extra/", "USA/USA_51") as the game finds one: in the mod's gfx
// folder, then in the game's; .dds before .tga. Empty when there is none.
std::string find_picture(const char* folder, const std::string& name);

using tgl::read_physfs;

} // namespace se::game
