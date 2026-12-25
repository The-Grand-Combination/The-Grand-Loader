#pragma once

#include <cstdint>

#include "features/immigration/choices.h"

// What the choices do to the migration of the lockstep simulation.

namespace se::features::immigration {

// Whether a choice in force explains that this group moves from `origin` to `destination`.
bool guides(int country, uintptr_t origin, uintptr_t destination, const Group& group);

bool simulation_recognised();
bool hook_simulation();

} // namespace se::features::immigration
