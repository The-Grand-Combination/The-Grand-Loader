#pragma once

#include "config.h"

namespace se::features {

// direct_immigration: a button left of the national focus in the province view opens the "Direct
// Immigration" window, laid out by the mod's province_interface.gui and filled here: accepted / unaccepted
// and every culture of the player's country, and every pop type, once to attract and once to encourage
// emigration. A country may have two choices in force per national focus. What they do to migration and to
// the cost of administration is in immigration/simulation.h and immigration/cost.h.
void install_direct_immigration(const Config& config);

} // namespace se::features
