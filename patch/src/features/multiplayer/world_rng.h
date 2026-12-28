#pragma once

#include "config.h"

namespace cp::features {

// The world's embedded random generator (world+0xB4) is seeded from each machine's clock. One of its readers
// runs in lockstep: the daily roll that decides whether a country's AI update runs today. That draw is taken
// from the global, counted, synchronised generator instead. The other readers run on one machine only.
void install_world_rng(const Config& config);

}  // namespace cp::features
