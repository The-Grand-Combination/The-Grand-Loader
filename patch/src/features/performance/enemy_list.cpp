#include "features/performance/enemy_list.h"

#include <vector>

#include "game/world.h"
#include "log.h"

namespace cp::features {

namespace {

using game::read32;

constexpr uint32_t kRelationWar = 0x34;

bool g_differs = false;
int32_t g_checked_day = -1;

bool list_matches_relations(uintptr_t country) {
    size_t count = game::country_count();
    std::vector<bool> enemy(count);
    for_each_enemy(country, [&](uint32_t index) {
        if (index < count) {
            enemy[index] = true;
        }
    });
    for (uint32_t i = 1; i < count; i++) {
        if (at_war_by_relation(country, i) != enemy[i]) {
            return false;
        }
    }
    return true;
}

} // namespace

bool at_war_by_relation(uintptr_t country, uint32_t index) {
    return read32(read32(read32(country + game::kCountryRelations) + index * 4) + kRelationWar) != 0;
}

bool enemy_lists_agree() {
    uintptr_t world = game::world();
    int32_t day = game::day(world);
    if (g_differs || day == g_checked_day) {
        return !g_differs;
    }
    g_checked_day = day;
    uintptr_t living = read32(world + game::kWorldLiving);
    uint32_t count = (read32(world + game::kWorldLiving + 4) - living) / 4;
    if (count == 0) {
        return true;
    }
    uintptr_t country = read32(living + static_cast<uint32_t>(day) % count * 4);
    if (!list_matches_relations(country)) {
        g_differs = true;
        logf("enemy lists: country %u's differs from its relations; fast_lender_search and fast_ai_target_scan "
             "read the relations from now on",
             read32(country + game::kCountryIndex));
    }
    return !g_differs;
}

} // namespace cp::features
