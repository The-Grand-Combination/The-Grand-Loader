#pragma once

#include "config.h"

namespace cp::features {

// condition_profiler: which condition of each decision, event, pop chance and CB block ends it, what each one
// costs, and the order that would cost least (docs/profilers/condition-profiler.md).
// After install_decision_cull: that one classifies the decisions' conditions before the probes go in.
void install_condition_profiler(const Config& config);

}  // namespace cp::features
