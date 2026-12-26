// fast_region_scopes: a condition on the owners of a huge region asks each country once.
//
// CRegionScopeTrigger::Evaluate (0x008C5DA0, vtable slot 0x00E30608, thiscall (scope) RET 4) is what
// `REGION = { ... }` runs in a condition: it walks the region's province list (region = trigger+0x1C, first
// node +0x08, node {province index, ?, next +8}), puts the index in a copy of the scope (+0x10) and returns
// true at the first province for which every child passes. Mods define a "region" with every land province:
// GFM's has 3632, and one decision asks it `owner = { primary_culture = uzbek vassal_of = THIS }` for
// nearly every country, every day (2.8 ms of a game day).
//
// `owner = { ... }` is a CContextTrigger (0x008B94B0) whose target (+0x1C) has token 0x295: FUN_00876240 makes
// a scope with the owner's tag and index (province +0x128/+0x12C), province 0, and all else as in the region's
// scope, which is the same for every province. Its children see nothing of the province but its owner.
//
// So when the region is larger than the country list and its first child is such an `owner` block made only
// of the triggers in kPure (they read the scope's country, THIS, FROM and global state, and write nothing),
// the block is asked once per country. If no country passes, no province's owner does, the first child fails
// for every province, and the answer is false. If one passes, or anything is not as described, the original
// runs. Same result either way, no random numbers involved.
//
// Runs on the worker threads of parallel_decisions / parallel_events too: it keeps no state.

#include "features/performance/region_scopes.h"

#include <cstdint>
#include <cstring>

#include "game/triggers.h"
#include "hooks/memory.h"
#include "log.h"

namespace cp::features {

namespace {

constexpr uint32_t kRegionEvaluateSlotRva = 0x00A30608; // CRegionScopeTrigger::vftable 0x00E305F0 + 0x18
constexpr uint32_t kRegionEvaluateRva = 0x004C5DA0;
constexpr uint32_t kContextVtableRva = 0x00A2FBE0; // CContextTrigger::vftable
constexpr uint32_t kTriggerValue = 0x1C;           // the region, or the target of a CContextTrigger
constexpr uint32_t kRegionCount = 0x10;
constexpr uint32_t kTargetToken = 0x00;
constexpr uint32_t kTargetCountryIndex = 0x10C; // non-zero: a fixed country instead of a token
constexpr uint32_t kOwnerToken = 0x295;
constexpr uint32_t kScopeValid = 0x1C; // u8
constexpr int kMaxDepth = 8;

constexpr uint32_t kPure[] = {
    0x00A315E8, // CPrimaryCultureTrigger
    0x00A310A8, // CVassalOfTrigger
    0x00A30D28, // CWarWithTrigger
    0x00A30C80, // CTagTrigger
    0x00A30EE8, // CIsAiTrigger
};

struct Children {
    uint32_t begin, end;
};
inline Children children(uintptr_t block) {
    return {game::read32(block + game::kTriggerBlockBegin), game::read32(block + game::kTriggerBlockEnd)};
}

bool pure(uintptr_t trigger, int depth);

bool all_pure(uintptr_t block, int depth) {
    if (depth > kMaxDepth) {
        return false;
    }
    Children list = children(block);
    for (uint32_t at = list.begin; at != list.end; at += 4) {
        if (!pure(game::read32(at), depth)) {
            return false;
        }
    }
    return true;
}

bool pure(uintptr_t trigger, int depth) {
    uint32_t vtable = static_cast<uint32_t>(game::read32(trigger) - hooks::exe_base());
    if (vtable == game::kAndTriggerVtableRva || vtable == game::kOrTriggerVtableRva ||
        vtable == game::kNotTriggerVtableRva) {
        return all_pure(trigger, depth + 1);
    }
    for (uint32_t known : kPure) {
        if (vtable == known) {
            return true;
        }
    }
    return false;
}

// Whether the region's first child is an `owner` block that no country passes.
bool no_owner_passes(uintptr_t region_trigger, const void* scope) {
    uintptr_t manager = game::read32(hooks::exe_addr(game::kCountryManagerPtrRva));
    uintptr_t region = game::read32(region_trigger + kTriggerValue);
    if (!manager || !region) {
        return false;
    }
    int countries = static_cast<int>(game::read32(manager + 8) - game::read32(manager + 4)) / 4;
    if (countries < 2 || static_cast<int>(game::read32(region + kRegionCount)) <= countries) {
        return false;
    }
    Children outer = children(region_trigger);
    if (outer.begin == outer.end) {
        return false;
    }
    uintptr_t owner = game::read32(outer.begin);
    if (game::read32(owner) != hooks::exe_addr(kContextVtableRva)) {
        return false;
    }
    uintptr_t target = game::read32(owner + kTriggerValue);
    if (!target || game::read32(target + kTargetToken) != kOwnerToken ||
        game::read32(target + kTargetCountryIndex) != 0 || !all_pure(owner, 0)) {
        return false;
    }
    alignas(8) unsigned char copy[game::kScopeBuffer] = {};
    std::memcpy(copy, scope, game::kScopeBytes);
    if (copy[kScopeValid] == 0) {
        return false;
    }
    std::memset(copy + game::kScopeProvince, 0, 4);
    uint32_t array = game::read32(manager + 4);
    Children block = children(owner);
    for (int i = 0; i < countries; i++) {
        uint32_t country = game::read32(array + i * 4);
        if (!country) {
            return false;
        }
        std::memcpy(copy + game::kScopeTag, reinterpret_cast<const void*>(country + game::kCountryTag), 4);
        std::memcpy(copy + game::kScopeIndex, &i, 4);
        bool passes = true;
        for (uint32_t at = block.begin; passes && at != block.end; at += 4) {
            passes = game::evaluate(game::read32(at), copy);
        }
        if (passes) {
            return false;
        }
    }
    return true;
}

} // namespace

char __fastcall evaluate_region_scope(void* self, void* edx, void* scope) {
    if (no_owner_passes(reinterpret_cast<uintptr_t>(self), scope)) {
        return 0;
    }
    return reinterpret_cast<game::EvaluateFn>(hooks::exe_addr(kRegionEvaluateRva))(self, edx, scope);
}

void install_region_scopes(const Config& config) {
    if (!config.fast_region_scopes) {
        logf("fast_region_scopes: disabled");
        return;
    }
    if (!hooks::replace_pointer(hooks::exe_addr(kRegionEvaluateSlotRva), hooks::exe_addr(kRegionEvaluateRva),
                                reinterpret_cast<uintptr_t>(&evaluate_region_scope))) {
        log_off("fast_region_scopes: site %08X not recognised, off",
                hooks::listing_va(kRegionEvaluateSlotRva));
        return;
    }
    logf("fast_region_scopes: active, owner conditions on regions larger than the country list");
}

} // namespace cp::features
