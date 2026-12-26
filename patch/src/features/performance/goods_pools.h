#pragma once

#include "config.h"

namespace cp::features {

// `fast_goods_pools`: five of the economy's loops over goods pools find the goods in use 16 at a time.
void install_goods_pools(const Config& config);

} // namespace cp::features
