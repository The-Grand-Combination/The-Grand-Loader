#pragma once

#include <string>

// What the choices cost, and how well they work for what is paid: both through the administration spending.

namespace se::features::immigration {

// How much of the choices' effect the country pays for, 0-kFullEffect (rules.h).
int effect_of(int country);

// `text` with $VALUE$ (percent) and $MONEY$ (a day) replaced by what `choices` add to the administration of
// the player's country, and $EFFECT$ by how well its choices work now (percent). Main thread.
std::string with_cost(std::string text, int choices);

// A game is being entered: what was noted of the last one's costs is forgotten.
void forget_costs();

bool cost_recognised();
bool hook_cost(int percent_per_choice);

} // namespace se::features::immigration
