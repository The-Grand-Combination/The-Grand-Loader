#include "features/empty_non_sea_adjacent.h"

#include <cstdint>

#include "game/country_choice.h"
#include "game/effects.h"
#include "game/localisation.h"
#include "game/map.h"
#include "game/objects.h"
#include "game/triggers.h"
#include "hooks/memory.h"
#include "log.h"

// has_empty_non_sea_adjacent_province = yes / no, a new province trigger (docs/re/systems/triggers.md):
//
// - The game's has_empty_adjacent_province (CHasEmptyAdjacentProvinceTrigger_Evaluate 0x008D6A30) is true at
// the
//   first neighbour with owner 0. Sea provinces are neighbours and never have an owner, so it is always true
//   on the coast; and it does not read its yes / no.
// - This one asks what the effect random_empty_neighbor_province asks (RandomEmptyNeighbor_Collect
// 0x0088D1A0):
//   the neighbour is land (geography +0x2A) and has owner 0. So where it is true, that effect without a limit
//   finds a province. Like the effect, it takes every kind of neighbour entry (straits, impassable borders).
//   `= no` is the opposite. A scope without a province is false either way, as in CEmptyTrigger.
//
// The keyword is registered before cb_types.txt, events and decisions are read (the CALL CBManager_Load,
// chained). The trigger is built as a has_empty_adjacent_province one (token 0x6DF, 0x20 bytes; its slot 9
// keeps `yes` at +0x1C) with a copy of that vtable: slot 6 Evaluate, slot 10 the tooltip. Reads only game
// state, the same on every machine, and may run on any thread. The vanilla trigger is untouched.

namespace se::features {

namespace {

using game::read;

constexpr char kKeyword[] = "has_empty_non_sea_adjacent_province";
constexpr int kTokenHasEmptyAdjacentProvince = 0x6DF;
constexpr uint32_t kTemplateVtable = 0x00E30E08;   // CHasEmptyAdjacentProvinceTrigger::vftable
constexpr uint32_t kTemplateEvaluate = 0x008D6A30; // its slot 6
constexpr uint32_t kTriggerValue = 0x1C;           // u8: `= yes`

constexpr char kTextHave[] = "SE_HAVE_EMPTY_NON_SEA_ADJACENT_PROVINCE";
constexpr char kTextHaveNo[] = "SE_HAVE_NO_EMPTY_NON_SEA_ADJACENT_PROVINCE";

int g_token = 0;
uintptr_t g_prev_load = 0;
uintptr_t g_vtable_storage[game::kTriggerSlots + 1];
uintptr_t g_vtable = 0;

bool has_empty_land_neighbour(uint32_t province) {
    uintptr_t geo = read<uintptr_t>(game::province(province) + game::kProvinceGeo);
    uintptr_t end = read<uintptr_t>(geo + game::kGeoNeighbours + 4);
    for (uintptr_t e = read<uintptr_t>(geo + game::kGeoNeighbours); e < end; e += game::kNeighbourEntry) {
        uintptr_t other = game::province(read<uint32_t>(e + 4));
        if (read<int>(other + game::kProvinceOwner) == 0 &&
            read<uint8_t>(read<uintptr_t>(other + game::kProvinceGeo) + game::kGeoLand) != 0) {
            return true;
        }
    }
    return false;
}

// Slot 6: bool thiscall (CEventScope*), RET 4.
bool __fastcall evaluate(uintptr_t trigger, void*, uintptr_t scope) {
    int id = read<int>(scope + game::kScopeProvince);
    return id > 0 && has_empty_land_neighbour(static_cast<uint32_t>(id)) ==
                         (read<uint8_t>(trigger + kTriggerValue) != 0);
}

// Slot 10: thiscall (std::string* out, scope, bool negated, int depth), RET 0x10. `out` is uninitialised.
uintptr_t __fastcall tooltip(uintptr_t trigger, void*, uintptr_t out, uintptr_t, uint32_t negated, int) {
    bool wants_none = ((negated & 0xFF) != 0) == (read<uint8_t>(trigger + kTriggerValue) != 0);
    game::construct_string(out, game::localised(wants_none ? kTextHaveNo : kTextHave) + "\n");
    return out;
}

bool build(uintptr_t block, uintptr_t parser, int token, uintptr_t& result) {
    if (!g_token || token != g_token) {
        return false;
    }
    uintptr_t trigger = game::build_trigger_template(block, parser, kTokenHasEmptyAdjacentProvince,
                                                     hooks::exe_va(kTemplateVtable), result);
    if (trigger) {
        *reinterpret_cast<uintptr_t*>(trigger) = g_vtable;
    } else {
        logf("%s: a trigger could not be built", kKeyword);
    }
    return true;
}

// Replaces the CALL CBManager_Load (stdcall (manager, block)).
void __stdcall load_cbs(uintptr_t manager, uintptr_t block) {
    if (!g_token) {
        if (game::lexer_ready()) {
            g_token = game::add_token(kKeyword);
            logf("%s: trigger 0x%X", kKeyword, g_token);
        } else {
            logf("%s: the lexer is not ready before cb_types.txt; no trigger", kKeyword);
        }
    }
    reinterpret_cast<void(__stdcall*)(uintptr_t, uintptr_t)>(g_prev_load)(manager, block);
}

} // namespace

void install_empty_non_sea_adjacent(const Config& config) {
    if (!config.has_empty_non_sea_adjacent_province) {
        logf("%s: disabled", kKeyword);
        return;
    }
    uintptr_t base = hooks::exe_va(kTemplateVtable);
    if (read<uintptr_t>(base + game::kTriggerSlotEvaluate * 4) != hooks::exe_va(kTemplateEvaluate)) {
        log_off("%s: vtable %08X not recognised, off", kKeyword, kTemplateVtable);
        return;
    }
    g_vtable = game::copy_trigger_vtable(base, g_vtable_storage, reinterpret_cast<uintptr_t>(&evaluate),
                                         reinterpret_cast<uintptr_t>(&tooltip));
    if (!game::add_trigger_builder(&build)) {
        log_off("%s: no trigger factory hook, off", kKeyword);
        return;
    }
    if (!hooks::chain_call_logged(kKeyword, game::kCbManagerLoadCall, game::kCbManagerLoad,
                                  reinterpret_cast<uintptr_t>(&load_cbs), g_prev_load)) {
        log_off("%s: site %08X could not be hooked, off", kKeyword, game::kCbManagerLoadCall);
        return;
    }
    logf("%s: active, a new province trigger", kKeyword);
}

} // namespace se::features
