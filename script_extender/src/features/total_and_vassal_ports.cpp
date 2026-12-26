#include "features/total_and_vassal_ports.h"

#include <cstdint>
#include <string>

#include "game/country_choice.h"
#include "game/effects.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "game/triggers.h"
#include "hooks/memory.h"
#include "log.h"

// total_and_vassal_num_of_ports = x, a new country trigger (docs/re/systems/triggers.md, "Counting ports"):
//
// - The game's total_num_of_ports (CTotalNumOfPortsTrigger_Evaluate 0x008C00C0) is `country+0xDD4 >= x`. That
//   counter is every owned province with a port, overseas and colonial ones included.
// - This one adds the same counter of every country in the list at +0xD38: the living vassals, puppets and
//   substates. Subjects of a subject and sphere members are not followed.
// - Country_Recalculate (0x00515490) refreshes the counter and the list together, so a new subject counts
//   from the same moment as in num_of_vassals.
//
// The keyword is registered before cb_types.txt, events and decisions are read (the CALL CBManager_Load,
// chained). The trigger is built as a total_num_of_ports one (token 0x782, 0x20 bytes; its slot 9 keeps x at
// +0x1C, and 0 for THIS / FROM) with a copy of that vtable: slot 6 Evaluate, slot 10 the tooltip. Reads only
// game state, the same on every machine, and may run on any thread. The vanilla trigger is untouched.

namespace se::features {

namespace {

using game::read;

constexpr char kKeyword[] = "total_and_vassal_num_of_ports";
constexpr int kTokenTotalNumOfPorts = 0x782;
constexpr uint32_t kTemplateVtable = 0x00E30318;   // CTotalNumOfPortsTrigger::vftable
constexpr uint32_t kTemplateEvaluate = 0x008C00C0; // its slot 6
constexpr uint32_t kTriggerValue = 0x1C;           // int: x

constexpr uint32_t kCountrySubjects = 0xD38; // vector<{tag, index}>, end +0xD3C
constexpr uint32_t kCountryTotalPorts = 0xDD4;
constexpr uint32_t kSubjectEntry = 8;
constexpr uint32_t kSubjectIndex = 4;

constexpr char kTextAtLeast[] = "SE_TOTAL_AND_VASSAL_NUM_OF_PORTS_AT_LEAST";
constexpr char kTextLessThan[] = "SE_TOTAL_AND_VASSAL_NUM_OF_PORTS_LESS_THAN";
constexpr char kPlaceholder[] = "$VALUE$";

int g_token = 0;
uintptr_t g_prev_load = 0;
uintptr_t g_vtable_storage[game::kTriggerSlots + 1];
uintptr_t g_vtable = 0;

int combined_ports(uintptr_t country) {
    int ports = read<int>(country + kCountryTotalPorts);
    uintptr_t end = read<uintptr_t>(country + kCountrySubjects + 4);
    for (uintptr_t e = read<uintptr_t>(country + kCountrySubjects); e < end; e += kSubjectEntry) {
        ports += read<int>(game::country(read<int>(e + kSubjectIndex)) + kCountryTotalPorts);
    }
    return ports;
}

// Slot 6: bool thiscall (CEventScope*), RET 4.
bool __fastcall evaluate(uintptr_t trigger, void*, uintptr_t scope) {
    uintptr_t country = game::country(read<int>(scope + game::kScopeCountryIndex));
    return combined_ports(country) >= read<int>(trigger + kTriggerValue);
}

// Slot 10: thiscall (std::string* out, scope, bool negated, int depth), RET 0x10. `out` is uninitialised.
uintptr_t __fastcall tooltip(uintptr_t trigger, void*, uintptr_t out, uintptr_t, uint32_t negated, int) {
    std::string text = game::localised((negated & 0xFF) != 0 ? kTextLessThan : kTextAtLeast);
    size_t at = text.find(kPlaceholder);
    if (at != std::string::npos) {
        text.replace(at, sizeof(kPlaceholder) - 1, std::to_string(read<int>(trigger + kTriggerValue)));
    }
    game::construct_string(out, text + "\n");
    return out;
}

bool build(uintptr_t block, uintptr_t parser, int token, uintptr_t& result) {
    if (!g_token || token != g_token) {
        return false;
    }
    uintptr_t trigger = game::build_trigger_template(block, parser, kTokenTotalNumOfPorts,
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

void install_total_and_vassal_ports(const Config& config) {
    if (!config.total_and_vassal_num_of_ports) {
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
    logf("%s: active, a new country trigger", kKeyword);
}

} // namespace se::features
