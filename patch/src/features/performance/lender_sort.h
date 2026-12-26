#pragma once

#include "config.h"

namespace cp::features {

// `fast_lender_sort`: a country that borrows orders the lenders with the bank money read once per country.
void install_lender_sort(const Config& config);

} // namespace cp::features
