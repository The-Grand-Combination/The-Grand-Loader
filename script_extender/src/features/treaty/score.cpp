#include "features/treaty/internal.h"

#include <vector>

#include "game/console.h"
#include "game/map.h"

// The AI's answer to a treaty: its score of the terms and the money.

namespace se::features::treaty_impl {

namespace {

constexpr uint32_t kCheatAiAcceptAll = 0x012589A7;  // u8, toggled by the yesmen console command
constexpr uint32_t kUnitsSumStrength = 0x005DCBD0;  // stdcall (unit list, int* land, int* naval), adds
constexpr uint32_t kRelationValue = 0x3C;
constexpr uint32_t kRelationMax = 0x0131B1E8;

int64_t strength(int country) {
    int land = 0, naval = 0;
    using SumFn = void(__stdcall*)(uintptr_t, int*, int*);
    fn<SumFn>(kUnitsSumStrength)(game::country(country) + game::kCountryArmies, &land, &naval);
    return static_cast<int64_t>(land) * 3 + naval;  // the peace offer's force balance: 0.75 land, 0.25 naval
}

// Whether `self` cares about a term that benefits the third country: it borders it, leads its sphere or
// is its overlord, or the land the term moves holds cores of `self`.
bool has_stake(int self, int third, uintptr_t g) {
    uintptr_t t = game::country(third);
    // none for a country yet to be released
    uintptr_t neighbours = read<uintptr_t>(t + game::kCountryNeighbours);
    if ((neighbours && read<uint8_t>(neighbours + self)) ||
        read<int>(t + game::kCountrySphereLeader) == self) {
        return true;
    }
    if ((read<uint8_t>(t + game::kCountryIsVassal) || read<uint8_t>(t + game::kCountryIsSubstate)) &&
        read<int>(t + game::kCountryOverlord) == self) {
        return true;
    }
    uintptr_t cb = read<uintptr_t>(g + kGoalCb);
    std::vector<uintptr_t> states;
    if (read<uint8_t>(cb + kCbAllAllowedStates)) {
        states = target_states(g);
    } else if (uint32_t id = read<uint32_t>(g + kGoalProvince)) {
        states.push_back(read<uintptr_t>(game::province(id) + game::kProvinceState));
    }
    for (uintptr_t st : states) {
        for (uintptr_t p = read<uintptr_t>(st + game::kStateProvinceIds);
             p < read<uintptr_t>(st + game::kStateProvinceIds + 4); p += 4) {
            if (is_core_of(read<uint32_t>(p), self)) {
                return true;
            }
        }
    }
    return false;
}

}  // namespace

bool is_core_of(uint32_t province_id, int country) {
    if (!province_id) {
        return false;
    }
    uintptr_t province = game::province(province_id);
    uintptr_t end = read<uintptr_t>(province + game::kProvinceCores + 4);
    for (uintptr_t c = read<uintptr_t>(province + game::kProvinceCores); c < end; c += 8) {
        if (read<int>(c + 4) == country) {
            return true;
        }
    }
    return false;
}

Score score_details(uintptr_t action, int self) {
    const Config& k = g_config;
    int a = read<int>(action + kActorIndex);
    int r = read<int>(action + kRecipientIndex);
    int other = self == a ? r : a;
    Score s;
    int64_t give = 0;
    for (size_t i = 0, n = goal_count(action); i < n; ++i) {
        if (!selected(action, i)) {
            continue;
        }
        uintptr_t g = goal(action, i);
        // x1000 -> x100
        int64_t cost = static_cast<int64_t>(peace_cost(g)) * repeat_percent(action, i) / 1000;
        bool core = is_core_of(read<uint32_t>(g + kGoalProvince), self);
        if (read<int>(g + kGoalActorIndex) == self) {
            int third = read<int>(g + kGoalThirdIndex);
            if (third && !has_stake(self, third, g)) {
                cost = cost * k.treaty_ai_third_party / 100;  // it goes to someone the AI does not care about
            }
            s.gain += core ? cost * k.treaty_ai_core_gain / 100 : cost;
        } else if (read<int>(g + kGoalReceiverIndex) == self) {
            give += core ? cost * k.treaty_ai_core_give / 100 : cost;
        }
    }
    int64_t m = read<int64_t>(action + kMoney);  // actor -> recipient
    int64_t to_self = self == r ? m : -m;
    int64_t per_point = k.treaty_ai_money_per_point > 0 ? k.treaty_ai_money_per_point : 1;
    int64_t money_points = to_self * 100 / (per_point * kMoneyOne);
    if (money_points > 0) {
        s.gain += money_points;
    } else {
        give -= money_points;
    }
    s.give = give * k.treaty_ai_give_weight / 100;

    int64_t ours = strength(self);
    int64_t theirs = strength(other);
    int64_t ratio = (theirs + 1) * 100 / (ours + 1);  // percent: 300 = the proposer is three times as strong
    int value = read<int>(relation(self, other) + kRelationValue);
    int max = read<int>(hooks::exe_va(kRelationMax));
    s.relation = max > 0 ? static_cast<int64_t>(value) * k.treaty_ai_relation * 100 / max : 0;
    if (value < 0 && ratio >= k.treaty_ai_coerce_ratio) {
        s.relation = -s.relation * k.treaty_ai_hostile / 100;
    }
    int64_t over = ratio > 100 ? ratio - 100 : 0;
    if (over > k.treaty_ai_power_cap) {
        over = k.treaty_ai_power_cap;
    }
    s.power = over * k.treaty_ai_power;  // (over / 100) x power, in points x 100
    // none: see has_stake
    uintptr_t neighbour_table = read<uintptr_t>(game::country(other) + game::kCountryNeighbours);
    bool neighbours = neighbour_table && read<uint8_t>(neighbour_table + self) != 0;
    if (neighbours) {
        s.power = s.power * k.treaty_ai_neighbour / 100;
    }
    s.total = s.gain - s.give + s.relation + s.power - static_cast<int64_t>(k.treaty_ai_reluctance) * 100;
    return s;
}

int score_for(uintptr_t action, int self) { return static_cast<int>(score_details(action, self).total); }

// The yesmen console command: the AI accepts everything (AI_EvaluateCommandChance honours it too).
bool yesmen() { return read<uint8_t>(hooks::exe_va(kCheatAiAcceptAll)) != 0; }

}  // namespace se::features::treaty_impl
