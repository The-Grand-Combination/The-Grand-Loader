#include "features/treaty/internal.h"

#include <cctype>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "features/treaty_ai_dismantle.h"
#include "features/treaty_ui.h"
#include "game/console.h"
#include "game/effects.h"
#include "game/localisation.h"
#include "log.h"

// Dismantling: the script effects and the console command, the turns waiting for a peace, the budget.

namespace se::features::treaty_impl {

namespace {

constexpr uint32_t kRelationAlliance = 0x28;  // agreement object (War_CanDeclare)

// Peace and dismantling
constexpr uint32_t kPeaceExecuteSlot = 0x00E344F4;  // CPeaceAction_vftable slot 32

constexpr uint32_t kPeaceExecute = 0x00916F00;      // thiscall (ctx), RET 4
constexpr uint32_t kWarAttackers = 0x2C;  // vector<{tag, index}>, the leader first
constexpr uint32_t kWarDefenders = 0x3C;
constexpr uint32_t kAddPendingAction = 0x005164C0;  // Country_AddPendingAction: ESI = country, EDI = action
// +0x40 country defines; there +0x50: secondary power rank x1000
constexpr uint32_t kEconomyDefines = 0x012586DC;

// Script effects (docs/re/systems/effects.md)
constexpr int kTokenReleaseVassal = 0x700;

constexpr uint32_t kReleaseVassalEffectVtable = 0x00E2B4AC;  // CReleaseVassalEffect, 0x2C bytes
constexpr uint32_t kEffectUsesThis = 0x1C;     // u8: `= THIS`
constexpr uint32_t kEffectUsesFrom = 0x1D;     // u8: `= FROM`
constexpr uint32_t kEffectTargetIndex = 0x24;  // `= TAG`: {tag, index} at +0x20
constexpr size_t kDismantleEffects = sizeof(g_dismantle_effects) / sizeof(g_dismantle_effects[0]);

// --- Dismantling ---------------------------------------------------------------------------------
//
// The script effects `dismantle = TAG` (the scope dismantles TAG) and `dismantled_by = TAG` (TAG dismantles
// the scope), each with a _gw form (treaty_dismantle_gw% of the points); TAG may be THIS or FROM. The
// dismantler imposes a forced treaty on the other. Its budget of war-score points depends on the
// dismantled: the leader of a war against the dismantler, a great power, a secondary power, the rest.
// Points past it cost the dismantler infamy (overflow_infamy). The turn waits while the two are at war
// (in a CB's on_po_accepted the peace has not ended the war yet) and is taken when a peace ends it, else
// at once. A human dismantler gets it as a pending action of its own, shown as the treaty editor
// (treaty_ui::show_forced), one at a time; what it sends is accepted at once. An AI dismantler picks its
// terms here (effects and peaces run on every machine, and the picking reads synced state only).
//
// The effect: the factory every effect block uses for its children (effect slot 4) builds a
// release_vassal effect for our tokens (its parse reads TAG / THIS / FROM), then gives it our vtable, a
// copy of CReleaseVassalEffect's with Execute and the tooltip replaced. docs/re/systems/effects.md.

struct Dismantle {
    int winner;
    int loser;
    int budget;
};

std::vector<Dismantle>& g_dismantles() {
    static std::vector<Dismantle> v;
    return v;
}  // turns waiting for the peace

// One turn per loser: a great-war peace runs the obligatory CB's on_po_accepted once per goal, and a
// mod's dismantle CB may be in the same peace. A second effect on a waiting loser only raises the budget.
void queue_dismantle(int winner, int loser, int budget) {
    for (Dismantle& d : g_dismantles()) {
        if (d.loser == loser) {
            d.budget = d.budget < budget ? budget : d.budget;
            logf("treaty: %d is already to be dismantled by %d; %d points now", loser, d.winner, d.budget);
            return;
        }
    }
    g_dismantles().push_back({winner, loser, budget});
}

uintptr_t g_peace_execute = 0;
uintptr_t g_effect_vtable_storage[kDismantleEffects]
                                 [kEffectSlots + 1];  // per effect: [0] = RTTI locator, then the slots

// The leader of either side of the war between the two (the first of the side).
bool leads_war_against(int loser, int winner) {
    uintptr_t war = read<uintptr_t>(relation(winner, loser) + kRelationWar);
    if (!war) {
        return false;
    }
    for (uint32_t side : {kWarAttackers, kWarDefenders}) {
        uintptr_t first = read<uintptr_t>(war + side);
        if (first != read<uintptr_t>(war + side + 4) && read<int>(first + 4) == loser) {
            return true;
        }
    }
    return false;
}

int dismantle_budget(int winner, int loser, bool gw) {
    const Config& k = g_config;
    int points = leads_war_against(loser, winner) ? k.treaty_dismantle_leader
                 : is_great_power(loser)          ? k.treaty_dismantle_gp
                 : is_secondary_power(loser)      ? k.treaty_dismantle_secondary
                                                  : k.treaty_dismantle_other;
    return gw ? points * k.treaty_dismantle_gw / 100 : points;
}

// A human winner's turn on one loser: a forced treaty in its own pending list, which the game shows to it
// through slot 13 (on its machine only, as Country_AddPendingAction does for any pending action).
void invite(int winner, int loser, int budget) {
    uintptr_t action = treaty::create(winner, loser);
    if (!action) {
        return;
    }
    treaty::set_budget(action, budget);
    add_pending(winner, action);
    logf("treaty: %d may dismantle %d (%d points)", winner, loser, budget);
}

// Takes every waiting turn whose two countries are at peace, in the order the effects ran.
void take_dismantles() {
    std::vector<Dismantle> waiting;
    std::vector<Dismantle> due;
    for (const Dismantle& d : g_dismantles()) {
        (read<uintptr_t>(relation(d.winner, d.loser) + kRelationWar) ? waiting : due).push_back(d);
    }
    g_dismantles().swap(waiting);
    int local = read<int>(game::world() + game::kWorldPlayerIndex);
    for (const Dismantle& d : due) {
        if (!exists(d.winner) || !exists(d.loser)) {
            continue;
        }
        if (!is_human(d.winner)) {
            treaty_ai::impose(g_config, d.winner, d.loser, d.budget);
        } else if (local == d.winner) {
            invite(d.winner, d.loser, d.budget);
        }
    }
}

// The effect's target (TAG, THIS or FROM), as CReleaseVassalEffect resolves it (0x0088E620), without its
// random-vassal case: THIS and FROM are read from the THIS scope (scope+0x24), a country or else the owner
// of its province.
int effect_target(uintptr_t effect, uintptr_t scope) {
    uintptr_t this_scope = read<uintptr_t>(scope + game::kScopeThis);
    auto owner = [](uint32_t province) {
        return province ? read<int>(game::province(province) + game::kProvinceOwner) : 0;
    };
    if (read<uint8_t>(effect + kEffectUsesThis)) {
        int index = read<int>(this_scope + game::kScopeCountryIndex);
        return index ? index : owner(read<uint32_t>(this_scope + game::kScopeProvince));
    }
    if (read<uint8_t>(effect + kEffectUsesFrom)) {
        int index = read<int>(this_scope + game::kScopeFromIndex);
        return index ? index : owner(read<uint32_t>(this_scope + game::kScopeFromProvince));
    }
    return read<int>(effect + kEffectTargetIndex);
}

// Which of the dismantle effects `effect` is, by its vtable.
const DismantleEffect& effect_kind(uintptr_t effect) {
    for (size_t i = 0; i < kDismantleEffects; ++i) {
        if (read<uintptr_t>(effect) == reinterpret_cast<uintptr_t>(&g_effect_vtable_storage[i][1])) {
            return g_dismantle_effects[i];
        }
    }
    return g_dismantle_effects[0];
}

// The two countries of the effect: dismantle: the scope dismantles the target; dismantled_by: the reverse.
void effect_sides(uintptr_t effect, uintptr_t scope, int& winner, int& loser) {
    int here = read<int>(scope + game::kScopeCountryIndex);
    int target = effect_target(effect, scope);
    bool reversed = effect_kind(effect).reversed;
    winner = reversed ? target : here;
    loser = reversed ? here : target;
}

// Effect slot 11, Execute: thiscall (scope, ?), RET 8.
void __fastcall dismantle_execute(uintptr_t effect, void*, uintptr_t scope, int) {
    int winner = 0, loser = 0;
    effect_sides(effect, scope, winner, loser);
    if (winner <= 0 || loser <= 0 || winner == loser || !exists(winner) || !exists(loser)) {
        logf("treaty: %s effect without two countries (%d on %d)", effect_kind(effect).keyword, winner,
             loser);
        return;
    }
    int budget = dismantle_budget(winner, loser, effect_kind(effect).gw);
    queue_dismantle(winner, loser, budget);
    logf("treaty: %d is to dismantle %d (%d points)%s", winner, loser, budget,
         read<uintptr_t>(relation(winner, loser) + kRelationWar) ? ", after the peace" : "");
    take_dismantles();
}

std::once_flag g_effect_texts_once;

using EffectTexts = std::map<std::string, std::string>;

EffectTexts& g_effect_texts() { static EffectTexts v; return v; }  // the tags' names and SE_DISMANTLE_EFFECT

const std::map<std::string, std::string>& effect_texts() {
    std::call_once(g_effect_texts_once, [] {
        std::vector<std::string> keys{"SE_DISMANTLE_EFFECT"};
        int count = read<int>(read<uintptr_t>(hooks::exe_va(game::kCountryManager)));
        for (int c = 1; c < count; ++c) {
            uint32_t tag = read<uint32_t>(game::country(c) + game::kCountryTag);
            keys.emplace_back(reinterpret_cast<const char*>(&tag), 3);
        }
        g_effect_texts() = game::read_localisation(keys);
    });
    return g_effect_texts();
}

std::string effect_text(const std::string& key) {
    auto it = effect_texts().find(key);
    return it == effect_texts().end() ? key : it->second;
}

// The country with tag `word` (any case), or 0.
int country_by_tag(std::string word) {
    if (word.size() != 3) {
        return 0;
    }
    for (char& ch : word) {
        ch = static_cast<char>(std::toupper(static_cast<unsigned char>(ch)));
    }
    int count = read<int>(read<uintptr_t>(hooks::exe_va(game::kCountryManager)));
    for (int c = 1; c < count; ++c) {
        uint32_t tag = read<uint32_t>(game::country(c) + game::kCountryTag);
        if (std::memcmp(&tag, word.data(), 3) == 0) {
            return c;
        }
    }
    return 0;
}

// The console command `dismantle <TAG> [<TAG>] [gw]`, for testing: the second country (the local player
// when left out) dismantles the first, as the dismantle (or dismantle_gw) effect would. On this machine
// only: in multiplayer it desyncs, as the game's own cheats do.
std::string console_dismantle(const std::vector<std::string>& args, bool& ok) {
    ok = false;
    std::vector<std::string> tags;
    bool gw = false;
    for (const std::string& a : args) {
        if (_stricmp(a.c_str(), "gw") == 0) {
            gw = true;
        } else {
            tags.push_back(a);
        }
    }
    if (tags.empty() || tags.size() > 2) {
        return "Usage: dismantle <loser TAG> [<winner TAG>] [gw]";
    }
    int loser = country_by_tag(tags[0]);
    int winner =
        tags.size() == 2 ? country_by_tag(tags[1]) : read<int>(game::world() + game::kWorldPlayerIndex);
    if (loser <= 0 || winner <= 0 || winner == loser || !exists(winner) || !exists(loser)) {
        return "Needs two different existing countries";
    }
    int budget = dismantle_budget(winner, loser, gw);
    queue_dismantle(winner, loser, budget);
    bool war = read<uintptr_t>(relation(winner, loser) + kRelationWar) != 0;
    logf("treaty: console: %d is to dismantle %d (%d points)%s", winner, loser, budget,
         war ? ", after the peace" : "");
    take_dismantles();
    ok = true;
    return tag_name(winner) + " dismantles " + tag_name(loser) + ": " + std::to_string(budget) + " points" +
           (war ? ", after the peace" : "");
}

// Effect slot 9, the tooltip: thiscall (std::string* out, scope, std::string by value, int), RET 0x28.
// `out` is uninitialised (the result), and the callee destroys the string it got by value.
uintptr_t __fastcall dismantle_tooltip(uintptr_t effect, void*, uintptr_t out, uintptr_t scope,
                                       GameString by_value, int) {
    int winner = 0, loser = 0;
    effect_sides(effect, scope, winner, loser);
    int budget = winner > 0 && loser > 0 && winner != loser
                     ? dismantle_budget(winner, loser, effect_kind(effect).gw)
                     : 0;
    std::string text = effect_text("SE_DISMANTLE_EFFECT");
    text = replace(replace(replace(text, "$WINNER$", tag_name(winner)), "$COUNTRY$", tag_name(loser)),
                   "$POINTS$", std::to_string(budget));
    make_game_string(out, text);
    if (by_value.capacity > 15) {
        game_delete(const_cast<char*>(by_value.ptr));
    }
    return out;
}

// The effect factory's builder (game/effects.h): our tokens become a release_vassal effect with our vtable.
bool build_dismantle(uintptr_t block, uintptr_t parser, int token, uintptr_t& result) {
    size_t kind = kDismantleEffects;
    for (size_t i = 0; i < kDismantleEffects; ++i) {
        if (g_dismantle_effects[i].token && token == g_dismantle_effects[i].token) {
            kind = i;
        }
    }
    if (kind == kDismantleEffects) {
        return false;
    }
    uintptr_t effect = game::build_template(block, parser, kTokenReleaseVassal,
                                            hooks::exe_va(kReleaseVassalEffectVtable), result);
    if (effect) {
        *reinterpret_cast<uintptr_t*>(effect) =
            reinterpret_cast<uintptr_t>(&g_effect_vtable_storage[kind][1]);
        logf("treaty: %s effect read", g_dismantle_effects[kind].keyword);
    } else {
        logf("treaty: a dismantle effect could not be built");
    }
    return true;
}

// Replaces CPeaceAction slot 32: the turns waiting for this peace are taken once it has ended the war.
void __fastcall peace_execute(uintptr_t self, void*, void* context) {
    reinterpret_cast<void(__fastcall*)(uintptr_t, void*, void*)>(g_peace_execute)(self, nullptr, context);
    if (!g_dismantles().empty()) {
        take_dismantles();
    }
}

}  // namespace

bool is_great_power(int country) {
    return read<uint8_t>(game::country(country) + game::kCountryGreatPower) != 0;
}

// The two hold an alliance: the agreement object at Relation+0x28, which War_CanDeclare checks (I: owned
// by one side, so both directions are read).
bool allied(int a, int b) {
    return read<uintptr_t>(relation(a, b) + kRelationAlliance) != 0 ||
           read<uintptr_t>(relation(b, a) + kRelationAlliance) != 0;
}

// is_secondary_power: civilized, not a great power, ranked up to the define.
bool is_secondary_power(int country) {
    uintptr_t c = game::country(country);
    uintptr_t defines = read<uintptr_t>(read<uintptr_t>(hooks::exe_va(kEconomyDefines)) + 0x40);
    return read<uint8_t>(c + game::kCountryCivilized) && !read<uint8_t>(c + game::kCountryGreatPower) &&
           read<int>(c + game::kCountryRank) <= read<int>(defines + 0x50) / 1000;
}

void delete_treaty(uintptr_t action) {
    using DtorFn = void(__fastcall*)(uintptr_t, void*, int);
    read<DtorFn>(read<uintptr_t>(action))(action, nullptr, 1);
}

// The states a term moves from the loser (po_demand_state, po_transfer_provinces).
std::vector<uintptr_t> states_moved(const treaty::Term& term) {
    // po_demand_province (the plugin's) moves one province: its state stands for it in the land rules
    if (!has_peace_option(term.cb, game::kPoDemandState) &&
        !has_peace_option(term.cb, kPoTransferProvinces) && !treaty_ui::takes_one_province(term.cb)) {
        return {};
    }
    if (!read<uint8_t>(term.cb + kCbAllAllowedStates)) {
        uintptr_t state =
            term.province ? read<uintptr_t>(game::province(term.province) + game::kProvinceState) : 0;
        return state ? std::vector<uintptr_t>{state} : std::vector<uintptr_t>{};
    }
    uint8_t g[kWarGoalSize];
    build_goal(g, term);
    return target_states(reinterpret_cast<uintptr_t>(g));
}

// Percent of a CB's value to an AI dismantler: its `ai_dismantle_weight` (default 100).
int ai_weight(uintptr_t cb) {
    auto it = g_ai_weight_percent().find(cb);
    return it == g_ai_weight_percent().end() ? 100 : it->second;
}

// Appends `action` to the country's pending list; the game shows it through slot 13 when the country is
// the local player (Country_AddPendingAction appends for the local player only).
void add_pending(int country, uintptr_t action) {
    uintptr_t c = game::country(country);
    uintptr_t f = hooks::exe_va(kAddPendingAction);
    __asm {
        push esi
        push edi
        mov esi, c
        mov edi, action
        call f
        pop edi
        pop esi
    }
}

std::string tag_name(int index) {
    if (index <= 0) {
        return "?";
    }
    uint32_t tag = read<uint32_t>(game::country(index) + game::kCountryTag);
    return effect_text(std::string(reinterpret_cast<const char*>(&tag), 3));
}

void install_dismantle() {
    uintptr_t base = hooks::exe_va(kReleaseVassalEffectVtable);
    for (auto& storage : g_effect_vtable_storage) {
        game::copy_effect_vtable(base, storage, reinterpret_cast<uintptr_t>(&dismantle_tooltip),
                                 reinterpret_cast<uintptr_t>(&dismantle_execute));
    }
    if (!game::add_effect_builder(&build_dismantle)) {
        logf("treaty: no effect factory hook; no dismantle effect");
        return;
    }
    g_peace_execute = hooks::exe_va(kPeaceExecute);
    if (!hooks::replace_pointer(hooks::exe_va(kPeaceExecuteSlot), g_peace_execute,
                                reinterpret_cast<uintptr_t>(&peace_execute))) {
        logf("treaty: CPeaceAction's Execute slot could not be replaced; dismantling waits for no peace");
    }
    logf("treaty: dismantle, dismantle_gw, dismantled_by, dismantled_by_gw effects on");
    if (game::add_console_command("dismantle", "Dismantles a country (Script Extender, for testing)",
                                  {"loser TAG", "<winner TAG>", "<gw>"}, &console_dismantle)) {
        logf("treaty: console command dismantle <TAG> [<TAG>] [gw] on");
    }
}

}  // namespace se::features::treaty_impl
