#pragma once

#include <cstdint>

namespace cp::features {

// A country's own list of the countries it is at war with (+0xDA8, vector of {tag, index}). The game rebuilds it
// from relation+0x34 at every change (docs/re/systems/wars.md), so it answers "at war?" without reading one
// relation object per pair. Game thread only.

// False once a list was found to differ from the relations; the caller then reads the relations. Compares one
// living country a day.
bool enemy_lists_agree();

// Whether `country`'s relation with the country `index` holds a war: the slow way.
bool at_war_by_relation(uintptr_t country, uint32_t index);

template <typename Visit>
void for_each_enemy(uintptr_t country, Visit visit) {
    uintptr_t end = *reinterpret_cast<const uint32_t*>(country + 0xDAC);
    for (uintptr_t it = *reinterpret_cast<const uint32_t*>(country + 0xDA8); it < end; it += 8) {
        visit(*reinterpret_cast<const uint32_t*>(it + 4));
    }
}

} // namespace cp::features
