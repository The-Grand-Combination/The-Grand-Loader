#pragma once

#include "config.h"

namespace se::features {

// total_and_vassal_num_of_ports: a trigger of that name, total_num_of_ports of the scope's country plus that
// of each of its vassals, puppets and substates.
void install_total_and_vassal_ports(const Config& config);

} // namespace se::features
