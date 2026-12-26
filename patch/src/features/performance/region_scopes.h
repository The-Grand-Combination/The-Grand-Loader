#pragma once

#include "config.h"

namespace cp::features {

// The replacement of CRegionScopeTrigger::Evaluate and the original it falls back to (exposed for the
// comparison with the exe's own function).
char __fastcall evaluate_region_scope(void* self, void* edx, void* scope);

// `fast_region_scopes`: a region scope larger than the number of countries, `REGION = { owner = { ... } }`,
// asks each country once instead of the owner of every province.
void install_region_scopes(const Config& config);

} // namespace cp::features
