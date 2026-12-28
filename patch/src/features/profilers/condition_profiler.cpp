// condition_profiler: finds the blocks of conditions of decisions, events, pops and CBs, puts a probe on each
// (condition_probes.cpp) and writes a report per period of game years (condition_report.cpp).
//
// v2game.exe 3.04 (docs/re/systems/triggers.md, decisions.md, events.md, migration.md):
//   g_decisionManager (0x01319730): two vectors of CDecision*; potential +0x24, allow +0x40, ai_will_do +0x110.
//   g_eventManager (0x01319B80): vectors of CEvent* at +0x00 (country) and +0x20 (province);
//     trigger +0x30, mean_time_to_happen +0xC0.
//   g_popTypeDb (0x0131BB34): the chances of pop_types.txt as seven CAdditiveMTTH; the pop types at
//     +0x0C/+0x10, each with its own weights (CPopType_OnToken 0x0096C680).
//   g_cbManager (0x0131ACAC): vector of CCasusBelliType* at +0x0C, seven embedded AND blocks from +0x30 on.
//     cull_cb_checks classifies the children of can_use, so it does that before they move; what it asks by
//     itself (the attacker-only conditions) gets a block of its own.
//   CMeanTimeToHappen: vector of CMTTHModifier* at +0x0C. CAdditiveMTTH: modifiers +0x20, groups of them +0x08
//     (16 bytes each, a vector first). A CMTTHModifier is an AND block with a factor.
//
// The blocks are looked for at the first game hour, once everything is read, and again when one of the
// managers holds other objects. Nothing here changes a result.

#include "features/profilers/condition_profiler.h"

#include <cstdint>
#include <cstdio>
#include <string>

#include "features/performance/cb_cull.h"
#include "features/profilers/condition_probes.h"
#include "features/profilers/condition_report.h"
#include "game/string.h"
#include "game/world.h"
#include "hooks/hourly_tick.h"
#include "hooks/memory.h"
#include "log.h"

namespace cp::features {

namespace {

using namespace conditions;
using game::read32;

constexpr uint32_t kDecisionManagerPtrRva = 0xF19730;
constexpr uint32_t kDecisionLists[] = {0x0C, 0x28};
constexpr uint32_t kDecisionName = 0x08;
constexpr uint32_t kDecisionPotential = 0x24;
constexpr uint32_t kDecisionAllow = 0x40;
constexpr uint32_t kDecisionAiWillDo = 0x110;

constexpr uint32_t kEventManagerPtrRva = 0xF19B80;
constexpr uint32_t kCountryEvents = 0x00;
constexpr uint32_t kProvinceEvents = 0x20;
constexpr uint32_t kEventVtableRva = 0xA2C834;
constexpr uint32_t kEventId = 0x0C;
constexpr uint32_t kEventTrigger = 0x30;
constexpr uint32_t kEventMtth = 0xC0;

constexpr uint32_t kPopTypeDbPtrRva = 0xF1BB34;
constexpr uint32_t kPopTypes = 0x0C;
constexpr uint32_t kPopTypeVtableRva = 0xA365F8;
constexpr uint32_t kPopTypeName = 0x08;
struct NamedBlock {
    const char* name;
    uint32_t offset;
};
constexpr NamedBlock kChances[] = {
    {"migration_chance", 0x1C},     {"promotion_chance", 0x4C},          {"demotion_chance", 0x7C},
    {"conversion_chance", 0xAC},    {"assimilation_chance", 0xDC},       {"colonialmigration_chance", 0x10C},
    {"emigration_chance", 0x13C},
};
constexpr NamedBlock kPopTypeWeights[] = {{"country_migration_target", 0x90}, {"migration_target", 0xAC}};
// Vectors of weights by value: per issue, per ideology, per pop type.
constexpr NamedBlock kPopTypeVectors[] = {{"issues", 0x70}, {"ideologies", 0x80}, {"promote_to", 0xC8}};

constexpr uint32_t kCbManagerPtrRva = 0xF1ACAC;
constexpr uint32_t kCbTypes = 0x0C;
constexpr uint32_t kCbVtableRva = 0xA33724;
constexpr uint32_t kCbName = 0x14;
constexpr NamedBlock kCbBlocks[] = {
    {"is_valid", 0x30},        {"can_use", 0x4C},
    {"prerequisites", 0x68},   {"allowed_states_in_crisis", 0x84},
    {"allowed_states", 0xA0},  {"allowed_substate_regions", 0xBC},
    {"allowed_countries", 0xD8},
};

constexpr uint32_t kMtthVtableRva = 0xA2CEB0;
constexpr uint32_t kMtthModifiers = 0x0C;
constexpr uint32_t kMtthSize = 0x1C;
constexpr uint32_t kAdditiveVtableRva = 0xA2CEE8;
constexpr uint32_t kAdditiveGroups = 0x08;
constexpr uint32_t kAdditiveGroupSize = 0x10;
constexpr uint32_t kAdditiveModifiers = 0x20;
constexpr uint32_t kAdditiveSize = 0x30;
constexpr uint32_t kModifierVtableRva = 0xA2CE78;

constexpr size_t kNameMax = 96;
constexpr int32_t kDaysPerYear = 365;
constexpr int32_t kFirstReportDays = 30;
constexpr int32_t kReportEveryDays = 180;

int32_t g_period_days = 0;
int32_t g_first_day = -1;  // of the period
int32_t g_last_day = -1;
int32_t g_next_report = 0;
uintptr_t g_seen[4] = {};  // the first decision, event, pop type and CB type the probes were put on
int g_unexpected = 0;      // objects of another class than the expected one, left alone

struct Range {
    uint32_t begin, end;
};
Range range_at(uintptr_t vector) { return {read32(vector), read32(vector + 4)}; }

uintptr_t object_at(uint32_t ptr_rva) { return read32(hooks::exe_addr(ptr_rva)); }

uintptr_t first_of(uintptr_t vector) {
    Range r = range_at(vector);
    return r.begin != r.end ? read32(r.begin) : 0;
}

bool is_a(uintptr_t object, uint32_t vtable_rva) { return read32(object) == hooks::exe_addr(vtable_rva); }

void wrap_modifiers(uintptr_t vector, Kind kind, const std::string& owner, const std::string& part,
                    WrapCount& count) {
    int number = 0;
    for (Range r = range_at(vector); r.begin != r.end; r.begin += 4) {
        uintptr_t modifier = read32(r.begin);
        number++;
        if (is_a(modifier, kModifierVtableRva)) {
            wrap(modifier, kind, owner, part + " modifier " + std::to_string(number), count);
        } else {
            g_unexpected++;
        }
    }
}

// A block of weights: a CMeanTimeToHappen or a CAdditiveMTTH.
void wrap_weights(uintptr_t weights, Kind kind, const std::string& owner, const std::string& part,
                  WrapCount& count) {
    if (is_a(weights, kMtthVtableRva)) {
        wrap_modifiers(weights + kMtthModifiers, kind, owner, part, count);
    } else if (is_a(weights, kAdditiveVtableRva)) {
        wrap_modifiers(weights + kAdditiveModifiers, kind, owner, part, count);
        int group = 0;
        for (Range r = range_at(weights + kAdditiveGroups); r.begin != r.end; r.begin += kAdditiveGroupSize) {
            wrap_modifiers(r.begin, kind, owner, part + " group " + std::to_string(++group), count);
        }
    } else {
        g_unexpected++;
    }
}

void wrap_decisions(uintptr_t manager, WrapCount& count) {
    for (uint32_t list : kDecisionLists) {
        for (Range r = range_at(manager + list); r.begin != r.end; r.begin += 4) {
            uintptr_t decision = read32(r.begin);
            std::string name = game::string_at(decision + kDecisionName, kNameMax);
            wrap(decision + kDecisionPotential, Kind::decision, name, "potential", count);
            wrap(decision + kDecisionAllow, Kind::decision, name, "allow", count);
            wrap_weights(decision + kDecisionAiWillDo, Kind::decision, name, "ai_will_do", count);
        }
    }
}

void wrap_events(uintptr_t vector, const char* type, WrapCount& count) {
    for (Range r = range_at(vector); r.begin != r.end; r.begin += 4) {
        uintptr_t event = read32(r.begin);
        if (!is_a(event, kEventVtableRva)) {
            g_unexpected++;
            continue;
        }
        std::string name = std::string(type) + " " + std::to_string(read32(event + kEventId));
        wrap(event + kEventTrigger, Kind::event, name, "trigger", count);
        wrap_weights(event + kEventMtth, Kind::event, name, "mean_time_to_happen", count);
    }
}

void wrap_pops(uintptr_t db, WrapCount& count) {
    for (const NamedBlock& chance : kChances) {
        wrap_weights(db + chance.offset, Kind::pop, "pop_types.txt", chance.name, count);
    }
    for (Range r = range_at(db + kPopTypes); r.begin != r.end; r.begin += 4) {
        uintptr_t type = read32(r.begin);
        if (!is_a(type, kPopTypeVtableRva)) {
            continue;  // the null type
        }
        std::string name = game::string_at(type + kPopTypeName, kNameMax);
        for (const NamedBlock& weights : kPopTypeWeights) {
            wrap_weights(type + weights.offset, Kind::pop, name, weights.name, count);
        }
        for (const NamedBlock& vector : kPopTypeVectors) {
            Range items = range_at(type + vector.offset);
            uint32_t size = vector.offset == 0xC8 ? kAdditiveSize : kMtthSize;
            for (int i = 0; items.begin != items.end; items.begin += size, i++) {
                wrap_weights(items.begin, Kind::pop, name, std::string(vector.name) + " " + std::to_string(i),
                             count);
            }
        }
    }
}

void wrap_cbs(uintptr_t manager, WrapCount& count) {
    for (const CbPrepass& prepass : classify_cb_types()) {
        *prepass.block = make_block(*prepass.conditions, Kind::cb, game::string_at(prepass.type + kCbName, kNameMax),
                                    "can_use, asked once per attacker", count);
    }
    for (Range r = range_at(manager + kCbTypes); r.begin != r.end; r.begin += 4) {
        uintptr_t type = read32(r.begin);
        if (!is_a(type, kCbVtableRva)) {
            continue;  // the null type
        }
        std::string name = game::string_at(type + kCbName, kNameMax);
        for (const NamedBlock& block : kCbBlocks) {
            wrap(type + block.offset, Kind::cb, name, block.name, count);
        }
    }
}

void log_wrapped(const char* what, const WrapCount& count) {
    logf("condition_profiler: %s: %d blocks with a probe; left alone: %d of more than %zu conditions, %d regions",
         what, count.probes, count.too_large, kMaxConditions, count.regions);
}

// Puts the probes in when the managers hold objects not seen yet; false while something is not loaded.
bool attach() {
    uintptr_t decisions = object_at(kDecisionManagerPtrRva);
    uintptr_t events = object_at(kEventManagerPtrRva);
    uintptr_t pops = object_at(kPopTypeDbPtrRva);
    uintptr_t cbs = object_at(kCbManagerPtrRva);
    if (!decisions || !events || !pops || !cbs) {
        return false;
    }
    uintptr_t now[] = {first_of(decisions + kDecisionLists[0]), first_of(events + kCountryEvents),
                       first_of(pops + kPopTypes), first_of(cbs + kCbTypes)};
    if (now[0] == g_seen[0] && now[1] == g_seen[1] && now[2] == g_seen[2] && now[3] == g_seen[3]) {
        return true;
    }
    g_unexpected = 0;
    WrapCount in_decisions, in_events, in_pops, in_cbs;
    wrap_decisions(decisions, in_decisions);
    wrap_events(events + kCountryEvents, "country_event", in_events);
    wrap_events(events + kProvinceEvents, "province_event", in_events);
    wrap_pops(pops, in_pops);
    wrap_cbs(cbs, in_cbs);
    forget_sources();
    for (int i = 0; i < 4; i++) {
        g_seen[i] = now[i];
    }
    log_wrapped("decisions", in_decisions);
    log_wrapped("events", in_events);
    log_wrapped("pops", in_pops);
    log_wrapped("cbs", in_cbs);
    if (g_unexpected) {
        logf("condition_profiler: %d objects are not of the expected class and have no probe", g_unexpected);
    }
    return true;
}

void start_period(int32_t day) {
    reset_counters();
    g_first_day = day;
    g_next_report = day + kFirstReportDays;
}

void hourly_tick() {
    int32_t day = game::current_day();
    if (day < 0 || day == g_last_day || !attach()) {
        return;
    }
    if (g_first_day < 0 || day != g_last_day + 1) {  // a new game or a load
        if (g_first_day >= 0) {
            write_report(g_first_day, g_last_day);
        }
        start_period(day);
    } else if (day - g_first_day >= g_period_days) {
        write_report(g_first_day, day);
        start_period(day);
    } else if (day >= g_next_report) {
        write_report(g_first_day, day);
        g_next_report = day + kReportEveryDays;
    }
    g_last_day = day;
}

}  // namespace

void install_condition_profiler(const Config& config) {
    if (config.condition_profiler <= 0) {
        logf("condition_profiler: disabled");
        return;
    }
    if (!install_probes()) {
        log_off("condition_profiler: CAndTrigger / COrTrigger::Evaluate not recognised, off");
        return;
    }
    if (!hooks::on_hourly_tick(&hourly_tick)) {
        log_off("condition_profiler: hourly tick hook unavailable, off");
        return;
    }
    if (!install_text_capture()) {
        logf("condition_profiler: TriggerBlock_AddChild not reached as expected; conditions are named by their "
             "class");
    }
    g_period_days = config.condition_profiler * kDaysPerYear;
    logf("condition_profiler: active, one report per %d game year(s) (parallel_decisions and parallel_events "
         "are off meanwhile)",
         config.condition_profiler);
}

}  // namespace cp::features
