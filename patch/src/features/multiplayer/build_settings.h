#pragma once

#include <istream>
#include <map>
#include <string>

namespace cp::features {

// The settings of a plugin's .ini that must be the same on every machine of a game: key -> value, read as
// the plugins read them (comments, spacing and line endings do not count), without the keys that act only
// on the local machine (display, input, the network wait, logs). An unknown key counts: a false alarm is
// cheaper than a missed difference. Needs no game: tests/ covers it.
std::map<std::string, std::string> shared_settings(std::istream& ini);

}  // namespace cp::features
