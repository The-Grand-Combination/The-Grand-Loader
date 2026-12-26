#pragma once

namespace se::features::immigration {

// Puts the Direct Immigration button and window into the province_interface.gui the game reads, when a ticked mod
// brings them (interface/direct_immigration.txt: the Direct Immigration submod, or a mod with its files).
bool hook_gui_file();

} // namespace se::features::immigration
