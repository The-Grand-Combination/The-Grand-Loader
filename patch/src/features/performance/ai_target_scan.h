#pragma once

#include "config.h"

namespace cp::features {

// Before install_ai_relations_prefetch, which has nothing left to prefetch when the feature is on.
void install_ai_target_scan(const Config& config);
bool ai_target_scan_active();

} // namespace cp::features
