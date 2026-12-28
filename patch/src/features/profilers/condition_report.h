#pragma once

#include <cstdint>

namespace cp::features::conditions {

// Writes performance_patch_conditions_<year>.tsv next to v2game.exe with what was seen since `first_day`,
// and a summary in the log.
void write_report(int32_t first_day, int32_t last_day);

}  // namespace cp::features::conditions
