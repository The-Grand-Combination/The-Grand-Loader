#pragma once

#include <cstdint>

#include "config.h"

namespace cp::features {

// men of a full brigade in the game's own AI code (max_strength = 3 in units/*.txt)
constexpr int32_t kVanillaBrigadeMen = 3000;

// The thousands of men in `brigades` full brigades of `brigade_men` each (vanilla: brigades * 3).
constexpr int32_t thousands_of_men(int32_t brigades, int32_t brigade_men) {
    return static_cast<int32_t>(static_cast<int64_t>(brigades) * brigade_men / 1000);
}

// The full brigades of `brigade_men` each that fit in `thousands` of men (vanilla: thousands / 3).
constexpr int32_t brigades_within(int32_t thousands, int32_t brigade_men) {
    return static_cast<int32_t>(static_cast<int64_t>(thousands) * 1000 / brigade_men);
}

// The AI plans with the real size of its brigades (max_strength) instead of 3000 men for each.
void install_ai_brigade_size(const Config& config);

} // namespace cp::features
