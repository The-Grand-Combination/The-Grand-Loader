#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "features/immigration/rules.h"

// The choices of the "Direct Immigration" window: kept as country flags, changed by an order that every
// machine executes. What they do is in simulation.h and cost.h.

namespace se::features::immigration {

struct Choice {
    Action action;
    Target target;
    int object;         // index of the culture or pop type
    uintptr_t province; // CProvince*, the one in the flag's name
    std::string flag;
};

// The group a pop (or a group of migrants) belongs to, for one country.
struct Group {
    int culture; // index
    int type;    // index
    bool accepted;
    bool capital_only; // settles in state capitals only
};
Group group_of(uintptr_t pop, int country);

// Read from any thread, written on the main thread only while no worker runs.
const std::vector<Choice>& choices_of(int country);
bool in_force(const Choice& choice, int country);
bool colonial(const Choice& choice);
bool covers(const Choice& choice, const Group& group);

// Whether the choices send the group away from `province`.
bool sends_away(const std::vector<Choice>& list, int country, const Group& group, uintptr_t province);
// Where the migrants of `group` settle for a choice that attracts them, and whether it does.
uintptr_t settles_in(const Choice& c, const Group& group);
bool attracts(const std::vector<Choice>& list, int country, const Group& group, const Choice& c);

int owner_of(uintptr_t province);

// For the window. `object` is a CCulture* or CPopType*, 0 for the other targets.
bool is_chosen(int country, uintptr_t province, Action action, Target target, uintptr_t object);
bool any_chosen(int country, uintptr_t province);
int used(int country);  // choices in force in the whole country
int limit(int country); // two per national focus the country has
unsigned version();     // changes whenever a choice does

// Posts the player's order; the choice changes when the command executes, on every machine.
void request(Operation operation, Action action, Target target, uintptr_t object, uintptr_t province);

// Reads every country's choices from its flags: a game is being entered.
void read_all_choices();

bool order_recognised();
bool hook_order(bool log);

} // namespace se::features::immigration
