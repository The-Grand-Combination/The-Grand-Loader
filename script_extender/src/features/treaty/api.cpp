#include "features/treaty/internal.h"

#include <cstring>
#include <string>
#include <vector>

#include "log.h"

// The functions of features/treaty.h, for the editor (treaty_ui.cpp) and the AI dismantler.

namespace se::features {

using namespace treaty_impl;

namespace treaty {

bool enabled() { return g_vtable != 0 && g_action_token != 0; }

const std::vector<uintptr_t>& treaty_cbs() { return g_cbs(); }

uintptr_t create(int actor, int recipient) {
    uintptr_t action = enabled() ? new_treaty() : 0;
    if (!action) {
        return 0;
    }
    uintptr_t a = game::country(actor);
    uintptr_t r = game::country(recipient);
    using SetFn = void(__fastcall*)(uintptr_t, void*, uint32_t, int);
    reinterpret_cast<SetFn>(hooks::exe_va(0x0092C700))(action, nullptr, read<uint32_t>(a + game::kCountryTag),
                                                       actor);
    reinterpret_cast<SetFn>(hooks::exe_va(0x0092C720))(action, nullptr, read<uint32_t>(r + game::kCountryTag),
                                                       recipient);
    *reinterpret_cast<uint32_t*>(action + 0x18) = read<uint32_t>(game::world() + 0xB0C);
    return action;
}

void add_term(uintptr_t action, const Term& term) {
    size_t n = goal_count(action);
    std::vector<uint8_t> goals((n + 1) * kWarGoalSize);
    if (n) {
        std::memcpy(goals.data(), reinterpret_cast<void*>(goal(action, 0)), n * kWarGoalSize);
    }
    build_goal(goals.data() + n * kWarGoalSize, term);
    std::vector<int> flags(n + 1, 1);
    set_vector(action + kGoals, goals.data(), n + 1, kWarGoalSize);
    set_vector(action + kFlags, flags.data(), n + 1, 4);
}

void remove_term(uintptr_t action, size_t index) {
    size_t n = goal_count(action);
    if (index >= n) {
        return;
    }
    std::vector<uint8_t> goals(n * kWarGoalSize);
    std::memcpy(goals.data(), reinterpret_cast<void*>(goal(action, 0)), n * kWarGoalSize);
    goals.erase(goals.begin() + index * kWarGoalSize, goals.begin() + (index + 1) * kWarGoalSize);
    std::vector<int> flags(n - 1, 1);
    set_vector(action + kGoals, goals.data(), n - 1, kWarGoalSize);
    set_vector(action + kFlags, flags.data(), n - 1, 4);
}

std::vector<Term> terms(uintptr_t action) {
    std::vector<Term> out;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        uintptr_t g = goal(action, i);
        out.push_back({read<uintptr_t>(g + kGoalCb), read<int>(g + kGoalActorIndex),
                       read<int>(g + kGoalReceiverIndex), read<uint32_t>(g + kGoalProvince),
                       read<int>(g + kGoalThirdIndex)});
    }
    return out;
}

int budget(uintptr_t action) { return budget_of(action); }

bool is_notice(uintptr_t action) { return se::features::is_notice(action); }

uintptr_t clone(uintptr_t action) { return slot_clone(action, nullptr); }

void set_budget(uintptr_t action, int points) { *reinterpret_cast<int*>(action + kBudget) = points; }

int points(uintptr_t action) { return forced_points(action); }

int infamy_past_budget(int over) { return over > 0 ? overflow_infamy(over) : 0; }

bool is_pending(int country, uintptr_t action) {
    for (uintptr_t node = read<uintptr_t>(game::country(country) + game::kCountryPending); node;
         node = read<uintptr_t>(node + 8)) {
        if (read<uintptr_t>(node) == action) {
            return true;
        }
    }
    return false;
}

void remove_pending(int country, uintptr_t action) {
    uintptr_t c = game::country(country);
    for (uintptr_t node = read<uintptr_t>(c + game::kCountryPending); node;
         node = read<uintptr_t>(node + 8)) {
        if (read<uintptr_t>(node) != action) {
            continue;
        }
        uintptr_t prev = read<uintptr_t>(node + 4);
        uintptr_t next = read<uintptr_t>(node + 8);
        if (prev) {
            *reinterpret_cast<uintptr_t*>(prev + 8) = next;
        } else {
            *reinterpret_cast<uintptr_t*>(c + game::kCountryPending) = next;
        }
        if (next) {
            *reinterpret_cast<uintptr_t*>(next + 4) = prev;
        } else {
            *reinterpret_cast<uintptr_t*>(c + game::kCountryPending + 4) = prev;
        }
        *reinterpret_cast<int*>(c + game::kCountryPending + 8) -= 1;
        game_delete(reinterpret_cast<void*>(node));
        using DtorFn = void(__fastcall*)(uintptr_t, void*, int);
        read<DtorFn>(read<uintptr_t>(action))(action, nullptr, 1);
        return;
    }
}

int64_t money(uintptr_t action) { return read<int64_t>(action + kMoney); }

void set_money(uintptr_t action, int64_t amount) { *reinterpret_cast<int64_t*>(action + kMoney) = amount; }

std::string problem(uintptr_t action) {
    Problem why = treaty_problem(action);
    return why ? text(why) : std::string();
}

bool can_send(uintptr_t action) {
    uintptr_t f = hooks::exe_va(game::kCanPerform);
    bool result;
    __asm {
        push esi
        mov esi, action
        push 0
        call f
        mov result, al
        pop esi
    }
    return result;
}

bool is_human(int country) { return se::features::is_human(country); }

bool possible(int actor, int recipient) {
    return actor != recipient && exists(actor) && exists(recipient) &&
           !read<uintptr_t>(relation(actor, recipient) + kRelationWar);
}

int ai_score(uintptr_t action, int country) { return score_for(action, country); }

bool ai_accepts(uintptr_t action, int country) { return yesmen() || score_for(action, country) >= 0; }

int term_cost(const Term& term) {
    uint8_t g[kWarGoalSize];
    build_goal(g, term);
    return peace_cost(reinterpret_cast<uintptr_t>(g)) / 1000;
}

bool cb_usable(uintptr_t cb, int gains, int gives) {
    alignas(8) uint8_t outer[game::kEventScopeSize];
    alignas(8) uint8_t inner[game::kEventScopeSize];
    using ScopeCtorFn = void(__fastcall*)(void*, void*, void*);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(outer, nullptr, nullptr);
    fn<ScopeCtorFn>(game::kEventScopeCtor)(inner, nullptr, nullptr);
    auto set_country = [](uint8_t* scope, int index) {
        *reinterpret_cast<uint32_t*>(scope + game::kScopeCountryTag) =
            read<uint32_t>(game::country(index) + game::kCountryTag);
        *reinterpret_cast<int*>(scope + game::kScopeCountryIndex) = index;
    };
    // As CWarGoalDialog_FillCbList: the scope is the target (who gives), THIS the one who gains.
    set_country(outer, gives);
    set_country(inner, gains);
    *reinterpret_cast<void**>(outer + game::kScopeThis) = inner;
    using CanUseFn = bool(__fastcall*)(uintptr_t, void*, void*);
    return read<CanUseFn>(read<uintptr_t>(cb) + kCbCanUse)(cb, nullptr, outer);
}

bool cb_needs_country(uintptr_t cb) {
    return read<uintptr_t>(cb + kCbAllowedCountriesChildren + 4) !=
           read<uintptr_t>(cb + kCbAllowedCountriesChildren);
}

void log_country_conditions(uintptr_t cb, int gains, int gives, int third) {
    log_conditions_impl(cb, gains, gives, third);
}

bool country_allowed(uintptr_t cb, int gains, int gives, int third) {
    return scoped_allowed_country(cb, gains, gives, third);
}

bool cb_needs_province(uintptr_t cb) {
    bool states =
        read<uintptr_t>(cb + kCbAllowedStatesChildren + 4) != read<uintptr_t>(cb + kCbAllowedStatesChildren);
    return (states && !read<uint8_t>(cb + kCbAllAllowedStates)) || has_peace_option(cb, game::kPoDemandState);
}

bool cb_unsupported(uintptr_t cb) {
    return has_peace_option(cb, kPoAnnex) || has_peace_option(cb, kPoColony);
}

namespace {

// check_term's test, as a key (see term_problem): what the sim path and the editor both use.
Problem check_term_key(uintptr_t action, const Term& term) {
    if (cb_unsupported(term.cb)) {
        return "SE_TREATY_TERM_ANNEX";
    }
    if (!cb_usable(term.cb, term.actor, term.receiver)) {
        return "SE_TREATY_TERM_INVALID";
    }
    // One term per state: a second one would find the map already changed when the treaty is applied.
    uintptr_t state =
        term.province ? read<uintptr_t>(game::province(term.province) + game::kProvinceState) : 0;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        uintptr_t other = goal(action, i);
        uint32_t id = read<uint32_t>(other + kGoalProvince);
        bool same_state = state && id && read<uintptr_t>(game::province(id) + game::kProvinceState) == state;
        bool same_term = read<uintptr_t>(other + kGoalCb) == term.cb &&
                         read<int>(other + kGoalActorIndex) == term.actor && id == term.province &&
                         read<int>(other + kGoalThirdIndex) == term.third;
        if (same_state || same_term) {
            return "SE_TREATY_TERM_DUPLICATE";
        }
    }
    uint8_t g[kWarGoalSize];
    build_goal(g, term);
    return term_problem(action, reinterpret_cast<uintptr_t>(g));
}

}  // namespace

bool term_allowed(uintptr_t action, const Term& term) { return !check_term_key(action, term); }

std::string check_term(uintptr_t action, const Term& term) {
    Problem why = check_term_key(action, term);
    return why ? text(why) : std::string();
}

bool is_free(uintptr_t cb) { return is_free_cb(cb); }

bool is_dismantling(uintptr_t cb) { return is_dismantling_cb(cb); }

bool costs_infamy_when_forced(uintptr_t cb) { return charges_infamy(cb); }

int forced_cost(const Term& term) {
    uint8_t g[kWarGoalSize];
    build_goal(g, term);
    return dismantle_points(reinterpret_cast<uintptr_t>(g));
}

int forced_terms_infamy(uintptr_t action) { return forced_term_infamy(action); }

int term_points(uintptr_t action, size_t index) { return term_points_at(action, index, is_forced(action)); }

void add_free_terms(uintptr_t action) {
    int a = read<int>(action + kActorIndex);
    int r = read<int>(action + kRecipientIndex);
    for (uintptr_t cb : g_cbs()) {
        // Only terms that need no choice: no third country, no state to pick.
        if (!is_free_cb(cb) || !is_dismantling_cb(cb) || cb_unsupported(cb) || cb_needs_country(cb) ||
            cb_needs_province(cb) || !cb_usable(cb, a, r)) {
            continue;
        }
        Term term{cb, a, r, 0, 0};
        if (term_allowed(action, term)) {
            add_term(action, term);
        }
    }
}

void send(uintptr_t action, uintptr_t gui_owner) {
    using PtrFn = uintptr_t(__fastcall*)(uintptr_t, void*);
    uintptr_t command = read<PtrFn>(read<uintptr_t>(action) + 0x18)(action, nullptr);  // CreateCommand
    uintptr_t owner = read<PtrFn>(read<uintptr_t>(gui_owner) + kOwnerSessionOwner)(gui_owner, nullptr);
    uintptr_t session = read<uintptr_t>(owner + game::kSessionOwnerSession);
    using QueueFn = void(__fastcall*)(uintptr_t, void*, uintptr_t);
    read<QueueFn>(read<uintptr_t>(session) + game::kSessionQueueCommand)(session, nullptr, command);
    logf("treaty: %d proposes to %d (%u terms, money %lld)", read<int>(action + kActorIndex),
         read<int>(action + kRecipientIndex), static_cast<unsigned>(goal_count(action)),
         static_cast<long long>(money(action) / kMoneyOne));
}

// --- For the AI dismantler (treaty_ai_dismantle.cpp)

int ai_weight(uintptr_t cb) { return se::features::ai_weight(cb); }
bool goes_to_third(uintptr_t cb) { return se::features::goes_to_third(cb); }
bool is_partition(uintptr_t cb) { return se::features::is_partition_cb(cb); }
bool of_interest(const std::vector<uintptr_t>& states, int country) {
    return se::features::of_interest(states, country);
}
bool province_of_interest(uint32_t province, int country) {
    return se::features::province_of_interest(province, country);
}
std::vector<uintptr_t> states_moved(const Term& term) { return se::features::states_moved(term); }
bool is_core_of(uint32_t province, int country) { return se::features::is_core_of(province, country); }
bool allied(int a, int b) { return se::features::allied(a, b); }
bool is_great_power(int country) { return se::features::is_great_power(country); }
bool is_secondary_power(int country) { return se::features::is_secondary_power(country); }
int infamy_x1000(int country) { return read<int>(game::country(country) + game::kCountryInfamy); }
std::string tag_name(int country) { return se::features::tag_name(country); }
size_t goal_count(uintptr_t action) { return se::features::goal_count(action); }

int term_infamy(const Term& term) {
    uint8_t g[kWarGoalSize];
    build_goal(g, term);
    return infamy(reinterpret_cast<uintptr_t>(g));
}

void show_to_local_human(uintptr_t action, int country) {
    if (!is_human(country) || read<int>(game::world() + game::kWorldPlayerIndex) != country) {
        return;
    }
    uintptr_t notice = slot_clone(action, nullptr);
    if (notice) {
        *reinterpret_cast<int*>(notice + kBudget) = kNoticeBudget;
        add_pending(country, notice);
    }
}

void execute(uintptr_t action) {
    slot_execute(action, nullptr, nullptr);
    delete_treaty(action);
}

}  // namespace treaty

}  // namespace se::features
