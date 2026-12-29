#pragma once

#include <cstdint>
#include <string>
#include <vector>

// The plugin's own interface/ files, which the game does not list when a mod loads the plugin from its own
// .mod.

namespace se::game {

// The plugin folder as a PhysFS path (the game folder is the PhysFS root), e.g. "mod/script_extender".
std::string plugin_physfs_dir();

// The names of the files of the plugin's interface/ that match `pattern`, sorted.
std::vector<std::string> plugin_interface_files(const wchar_t* pattern);

// Reads one file into `target` (the application's sprite database or GUI), as EU3App_LoadResources does.
void parse_interface_file(uintptr_t target, const std::string& path);

// Has the game read the plugin's interface/*.gfx after its own. Hooks on first use; false when the site is
// not the expected one.
bool load_plugin_gfx();

} // namespace se::game
