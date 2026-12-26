#pragma once

#include <cstdint>

#include "config.h"

namespace cp::features {

// Before install_relations_prefetch, which leaves its prefetch for this scan out when the feature is on.
void install_lender_search(const Config& config);
bool lender_search_active();

// Adds to `total` what `country`, which may still borrow `need`, can get from every living country. False,
// with `total` untouched, when the original loop has to run.
bool sum_lenders(uintptr_t country, const int64_t* need, int64_t* total);

} // namespace cp::features
