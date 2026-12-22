#include "features/treaty/internal.h"

#include <algorithm>
#include <vector>

// What may be in a treaty: the check of one term, the points of a forced (dismantle) treaty, the check of
// the whole. Runs on every machine: a result depends on the game state only.

namespace se::features::treaty_impl {

namespace {

constexpr Problem kNoProblem = nullptr;

// Percent of a term's war score that it costs in a forced treaty: 0 when free, else `dismantle_cost`.
int dismantle_percent(uintptr_t cb) {
    if (is_free_cb(cb)) {
        return 0;
    }
    auto it = g_cost_percent().find(cb);
    return it == g_cost_percent().end() ? 100 : it->second;
}

}  // namespace

// Null when the term at `g` can be applied between the treaty's two countries now, else why not.
Problem term_problem(uintptr_t action, uintptr_t g) {
    int a = read<int>(action + kActorIndex);
    int r = read<int>(action + kRecipientIndex);
    uintptr_t cb = read<uintptr_t>(g + kGoalCb);
    int gains = read<int>(g + kGoalActorIndex);
    int gives = read<int>(g + kGoalReceiverIndex);
    if (!cb || !is_treaty_cb(cb)) {
        return "SE_TREATY_TERM_INVALID";
    }
    if (!goal_valid_scoped(g)) {
        return "SE_TREATY_TERM_INVALID";
    }
    if (!((gains == a && gives == r) || (gains == r && gives == a))) {
        return "SE_TREATY_TERM_SIDES";
    }
    if (has_peace_option(cb, kPoAnnex) || has_peace_option(cb, kPoColony)) {
        return "SE_TREATY_TERM_ANNEX";
    }
    if (has_peace_option(cb, game::kPoDemandState) || has_peace_option(cb, kPoTransferProvinces)) {
        // Provinces move: the giver keeps at least one state, and its capital. No capital (the country is
        // being released, or an earlier term of the same treaty emptied it): nothing can move.
        uintptr_t giver = game::country(gives);
        uint32_t capital = read<uint32_t>(giver + game::kCountryCapital);
        if (!capital) {
            return "SE_TREATY_TERM_LAST_STATE";
        }
        uintptr_t capital_state = read<uintptr_t>(game::province(capital) + game::kProvinceState);
        std::vector<uintptr_t> states;
        if (read<uint8_t>(cb + kCbAllAllowedStates)) {
            states = target_states(g);
        } else if (uint32_t id = read<uint32_t>(g + kGoalProvince)) {
            states.push_back(read<uintptr_t>(game::province(id) + game::kProvinceState));
        }
        for (uintptr_t st : states) {
            if (st == capital_state) {
                return "SE_TREATY_TERM_LAST_STATE";
            }
        }
        if (static_cast<int>(states.size()) >= read<int>(giver + game::kCountryStateCount)) {
            return "SE_TREATY_TERM_LAST_STATE";
        }
    }
    uint32_t id = read<uint32_t>(g + kGoalProvince);
    if (id) {
        uintptr_t province = game::province(id);
        if (read<int>(province + game::kProvinceOwner) != gives) {
            return "SE_TREATY_TERM_OWNER";
        }
        if (read<int>(province + game::kProvinceController) != gives) {
            return "SE_TREATY_TERM_OCCUPIED";
        }
        if (read<int>(game::country(gives) + game::kCountryStateCount) <= 1) {
            return "SE_TREATY_TERM_LAST_STATE";
        }
    }
    return kNoProblem;
}

// --- Forced (dismantle) treaties -------------------------------------------------------------------

int budget_of(uintptr_t action) { return read<int>(action + kBudget); }

bool is_forced(uintptr_t action) { return budget_of(action) > 0; }
bool is_notice(uintptr_t action) { return budget_of(action) == kNoticeBudget; }

// A treaty CB with `dismantle_free = yes`: free in a forced treaty, and chosen in it from the start.
// A treaty CB with `is_dismantling_cb = yes`: only these may be terms of a forced (dismantle) treaty.
bool is_dismantling_cb(uintptr_t cb) {
    return std::find(g_dismantling_cbs().begin(), g_dismantling_cbs().end(), cb) != g_dismantling_cbs().end();
}

bool is_free_cb(uintptr_t cb) {
    return std::find(g_free_cbs().begin(), g_free_cbs().end(), cb) != g_free_cbs().end();
}

// A treaty CB with `dismantle_infamy = yes`: in a forced treaty it costs its infamy, as in any treaty.
bool charges_infamy(uintptr_t cb) {
    return std::find(g_infamy_cbs().begin(), g_infamy_cbs().end(), cb) != g_infamy_cbs().end();
}

// The points of the term at `g` in a forced treaty.
int dismantle_points(uintptr_t g) {
    return static_cast<int>(static_cast<int64_t>(peace_cost(g)) *
                            dismantle_percent(read<uintptr_t>(g + kGoalCb)) / 100000);
}

// The infamy (x1000) the dismantle_infamy terms of a forced treaty cost.
int forced_term_infamy(uintptr_t action) {
    int total = 0;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        if (selected(action, i) && charges_infamy(read<uintptr_t>(goal(action, i) + kGoalCb))) {
            total += infamy(goal(action, i));
        }
    }
    return total;
}

// Percent the term at `i` costs for repeating: `repeat_cost` when an earlier selected term has the same CB
// and the same third country (more states freed for one people), else 100.
int repeat_percent(uintptr_t action, size_t i) {
    uintptr_t g = goal(action, i);
    uintptr_t cb = read<uintptr_t>(g + kGoalCb);
    auto it = g_repeat_percent().find(cb);
    if (it == g_repeat_percent().end()) {
        return 100;
    }
    int third = read<int>(g + kGoalThirdIndex);
    for (size_t j = 0; j < i; ++j) {
        uintptr_t other = goal(action, j);
        if (selected(action, j) && read<uintptr_t>(other + kGoalCb) == cb &&
            read<int>(other + kGoalThirdIndex) == third) {
            return it->second;
        }
    }
    return 100;
}

// The points of the term at `i` within the treaty: its war score (x dismantle_percent in a forced treaty),
// x repeat_percent.
int term_points_at(uintptr_t action, size_t i, bool forced) {
    uintptr_t g = goal(action, i);
    int64_t cost = peace_cost(g);  // x1000
    if (forced) {
        cost = cost * dismantle_percent(read<uintptr_t>(g + kGoalCb)) / 100;
    }
    return static_cast<int>(cost * repeat_percent(action, i) / 100 / 1000);
}

// What the winner takes in a forced treaty, in war-score points: each term's (term_points_at), and the
// money demanded.
int forced_points(uintptr_t action) {
    int points = 0;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        if (selected(action, i)) {
            points += term_points_at(action, i, true);
        }
    }
    int64_t demanded = -read<int64_t>(action + kMoney);
    int64_t per_point = g_config.treaty_ai_money_per_point > 0 ? g_config.treaty_ai_money_per_point : 1;
    if (demanded > 0) {
        points += static_cast<int>(demanded / (per_point * kMoneyOne));
    }
    return points;
}

// Infamy (x1000) for `over` points past the budget: the first costs min, each further one a little more,
// towards max (halfway there `half` points past).
int overflow_infamy(int over) {
    const Config& k = g_config;
    int64_t min = static_cast<int64_t>(k.treaty_dismantle_infamy_min) * 10;  // hundredths -> thousandths
    int64_t max = static_cast<int64_t>(k.treaty_dismantle_infamy_max) * 10;
    int64_t half = k.treaty_dismantle_infamy_half > 0 ? k.treaty_dismantle_infamy_half : 1;
    int64_t total = 0;
    for (int64_t i = 0; i < over; ++i) {
        total += min + (max - min) * i / (i + half);
    }
    return static_cast<int>(total);
}

// --- The treaty as a whole -----------------------------------------------------------------------

// Null when the treaty can be sent or applied as it is, else the key of the reason.
Problem treaty_problem(uintptr_t action) {
    int a = read<int>(action + kActorIndex);
    int r = read<int>(action + kRecipientIndex);
    if (!exists(a) || !exists(r) || a == r) {
        return "SE_TREATY_GONE";
    }
    if (read<uintptr_t>(relation(a, r) + kRelationWar)) {
        return "SE_TREATY_AT_WAR";
    }
    bool forced = is_forced(action);
    int64_t m = read<int64_t>(action + kMoney);
    if (forced && m > 0) {
        return "SE_TREATY_TERM_SIDES";  // the loser only gives
    }
    size_t count = 0;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        if (!selected(action, i)) {
            continue;
        }
        ++count;
        uintptr_t g = goal(action, i);
        if (forced &&
            (read<int>(g + kGoalActorIndex) != a || !is_dismantling_cb(read<uintptr_t>(g + kGoalCb)))) {
            return "SE_TREATY_TERM_SIDES";
        }
        if (Problem why = term_problem(action, g)) {
            return why;
        }
    }
    if (count == 0 && m == 0 && !forced) {  // a forced treaty may take nothing
        return "SE_TREATY_NO_TERMS";
    }
    int payer = m > 0 ? a : r;
    if (m != 0 && read<int64_t>(game::country(payer) + game::kCountryTreasury) < (m > 0 ? m : -m)) {
        return "SE_TREATY_MONEY_SHORT";
    }
    return kNoProblem;
}

}  // namespace se::features::treaty_impl
