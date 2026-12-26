#pragma once

#include <map>
#include <string>
#include <vector>

namespace se::game {

// The English text of each of `keys` from the localisation CSVs the game reads: the folders of the mods
// given with -mod= on the command line (in that order), then the game's own unless a mod replaces
// "localisation", then the plugin's (mod/script_extender/localisation, the texts of the Script Extender's
// own keys). A file with the name of an earlier one is skipped; the first definition of a key
// wins. "\n" becomes a newline, as in the game's loader. Keys without a definition are missing from the
// result. A key is looked up in the files the first time it is asked for, and kept: a call that asks for
// no new key reads nothing.
std::map<std::string, std::string> read_localisation(const std::vector<std::string>& keys);

// The text of `key`, or the key itself when it has none, as the game shows it; and "" when it has none.
std::string localised(const std::string& key);
std::string localised_or_empty(const std::string& key);

// Puts the texts of the `keys` the game's own table lacks into it (read_localisation; as Localize does for a
// missing key), so the game can show them; keys it has stay. Returns how many. Cheap when they are all there.
int add_missing_texts(const std::vector<std::string>& keys);

// The file the game reads for `relative` (e.g. L"common\cb_types.txt"): the first mod folder given with
// -mod= that has it (the order read_localisation uses), else the game's. Absolute; empty when neither has it.
// The plugin's own folder is never searched: a caller with a default file there falls back to it itself.
std::wstring game_file(const std::wstring& relative);

}  // namespace se::game
