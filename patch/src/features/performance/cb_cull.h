#pragma once

#include <cstdint>
#include <vector>

#include "config.h"

namespace cp::features {

// Skips the per-defender `can_use` evaluation of a casus belli type for the rest of the day once an
// attacker-only condition of that block has failed for the attacker. Only active inside the AI's daily
// war/diplomacy target scans; every other caller (UI, console, war planning) sees vanilla behaviour.
void install_cb_cull(const Config& config);

// For condition_profiler. The attacker-only conditions of one CB type, as the pre-pass asks them, in the
// script's order. An AND block put in `*block` is asked in place of the list.
struct CbPrepass {
    uintptr_t type;
    const std::vector<uintptr_t>* conditions;
    uintptr_t* block;
};

// Classifies the CB types now, which has to happen before their conditions move into probes, and returns
// one entry per real type; empty when cull_cb_checks is not active. Valid until the CB list changes.
std::vector<CbPrepass> classify_cb_types();

}  // namespace cp::features
