#pragma once

#include <cstddef>
#include <cstdint>
#include <vector>

// The arithmetic of condition_profiler (docs/profilers/condition-profiler.md), without the game: what was
// seen of one block of conditions, what an order of them costs, and the order that costs least.
//
// A condition "decides" when its answer ends the block: false in an AND block, true in an OR block.

namespace cp::features::conditions {

constexpr size_t kMaxConditions = 64;  // bits of a mask

// Which conditions decided (bit = position in the script), and in how many samples.
struct Outcome {
    uint64_t decided = 0;
    uint32_t count = 0;
};

// Adds one sample. At most `limit` different outcomes are kept: past that a new one takes the place of an
// outcome seen once, chosen by `random`, or is dropped when there is none.
void add_outcome(std::vector<Outcome>& outcomes, uint64_t decided, size_t limit, uint32_t random);

// Average cost of a call that evaluates the conditions in `order` and stops at the first that decides.
double expected_cost(const std::vector<Outcome>& outcomes, const std::vector<double>& cost,
                     const std::vector<uint8_t>& order);

// The order to put the conditions in: each time the one that decides the most of the samples still
// undecided per unit of cost. Conditions that decide nothing more keep their order, at the end. A
// condition in `pinned` is never moved ahead of one written before it. The script's order comes back
// when the new one is not cheaper.
std::vector<uint8_t> suggest_order(const std::vector<Outcome>& outcomes, const std::vector<double>& cost,
                                   uint64_t pinned);

}  // namespace cp::features::conditions
