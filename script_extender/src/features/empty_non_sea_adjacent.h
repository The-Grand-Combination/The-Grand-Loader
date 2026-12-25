#pragma once

#include "config.h"

namespace se::features {

// has_empty_non_sea_adjacent_province: a trigger of that name, true when a neighbour of the scope's province
// is land without an owner. The game's has_empty_adjacent_province also counts sea provinces.
void install_empty_non_sea_adjacent(const Config& config);

} // namespace se::features
