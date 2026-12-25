#pragma once

#include "config.h"

namespace cp::features {

// fix_migrant_culture: migrants who find no pop of their own culture where they arrive form one, instead of
// joining a pop of another culture of the same culture group and becoming that culture.
void install_migrant_culture(const Config& config);

} // namespace cp::features
