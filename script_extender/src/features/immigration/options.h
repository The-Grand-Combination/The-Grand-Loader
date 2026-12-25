#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "features/immigration/rules.h"

// What the rows of the "Direct Immigration" window offer. Nothing here knows a mod's content: the pop types
// and the cultures come from the game's own lists, with their localised names.

namespace se::features::immigration {

constexpr int kRows = 4;           // attract and encourage emigration, by culture, then by pop type
constexpr int kPinnedCultures = 2; // accepted and unaccepted: the first options of the culture rows

struct Option {
    Action action;
    Target target;
    uintptr_t object; // CCulture* or CPopType*, else 0
    std::string name; // its script name, else empty
    std::string tooltip;
    std::string search; // what the search box looks in
    std::string label;  // written on a culture's button
    int frame; // of the strip, or the pop type's in GFX_pops_mini; 0 = a culture's button, which has one
};

// Every option of row `row` for the player's country.
std::vector<Option> options_of(int row);

} // namespace se::features::immigration
