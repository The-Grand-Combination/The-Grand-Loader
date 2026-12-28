#pragma once

// The probes of condition_profiler: what is recorded of each block of conditions, and the script text of the
// conditions. Shared by condition_profiler.cpp (which finds the blocks) and condition_report.cpp.

#include <cstdint>
#include <deque>
#include <string>
#include <vector>

#include "features/profilers/condition_order.h"

namespace cp::features::conditions {

enum class Kind : uint8_t { decision, event, pop, cb };
constexpr int kKinds = 4;

constexpr uint32_t kSampleEvery = 64;  // one call in this many is sampled, on average

// Where a condition comes from in the script; ids into the text table.
struct Source {
    uint32_t text = 0;  // `key = value`, or the key alone for a block
    uint32_t file = 0;
    int32_t line = 0;
};

struct Condition {
    Source source;
    uint32_t timed = 0;
    uint64_t cycles = 0;   // over `timed`
    uint32_t decided = 0;  // samples it would have ended by itself
    uint32_t first = 0;    // samples it ended in the script's order
};

struct Block {
    Kind kind = Kind::decision;
    bool any = false;              // OR and NOT stop at the first true condition, the others at the first false
    uint32_t owner = 0;            // text id: the decision, event or pop type
    uint32_t part = 0;             // text id: potential, trigger, assimilation_chance modifier 3...
    const Block* parent = nullptr;  // the block it is nested in, when that one has a probe of its own
    std::vector<Condition> conditions;

    // Of the sampled calls, under the lock of the probes.
    uint32_t samples = 0;  // x kSampleEvery = calls, on average
    uint32_t passed = 0;
    uint64_t unsafe = 0;  // conditions that fault when the ones before them have failed
    std::vector<Outcome> outcomes;
};

// What wrapping one tree of conditions did.
struct WrapCount {
    int probes = 0;
    int too_large = 0;  // blocks of more than kMaxConditions, left alone
    int regions = 0;    // region scopes, left alone with what is inside them
};

// Hooks the parser so that the text of every condition is kept. Before the game reads its scripts.
bool install_text_capture();
// Prepares the probes' vtables; false when a site is not the expected one.
bool install_probes();

// Puts a probe on the block at `trigger` (an object with the conditions' vector at +0x08) and on the blocks
// nested in it. The simulation must not be running.
void wrap(uintptr_t trigger, Kind kind, const std::string& owner, const std::string& part, WrapCount& count);

// An AND block over `conditions`, which stay where they are; 0 when there are too few or too many to order.
// For code of ours that asks a list of conditions itself.
uintptr_t make_block(const std::vector<uintptr_t>& conditions, Kind kind, const std::string& owner,
                     const std::string& part, WrapCount& count);

std::deque<Block>& blocks();
const std::string& text(uint32_t id);
void forget_sources();   // after wrapping: the blocks have their own copy
void reset_counters();   // a new period
double cycles_per_ms();  // since install

}  // namespace cp::features::conditions
