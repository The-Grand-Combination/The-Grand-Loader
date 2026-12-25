#pragma once

#include <algorithm>
#include <cstdint>
#include <initializer_list>

// The arithmetic of Direct Immigration, apart from the game: how a choice travels in a command, and what it
// does to the migration chances and to the pull of a province. Integers only: every machine of a
// multiplayer game must get the same result.

namespace se::features::immigration {

enum class Action { kAttract, kEmigrate };
enum class Target { kAccepted, kUnaccepted, kCulture, kPopType };

// --- The order, as the one integer the command carries --------------------------------------------------

// kClear: every choice of the province, kClearAll: of the country; the target is ignored
enum class Operation { kAdd, kRemove, kClear, kClearAll };

struct Order {
    Operation operation;
    Action action;
    Target target;
    int object; // index of the culture or pop type; 0 for the other targets
    int province;
};

// Bit 30 marks the integer as ours: a province id, what the command carries otherwise, never has it.
// 28-29 operation, 27 action, 25-26 target, 13-24 object, 0-12 province.
constexpr int kOrderMark = 1 << 30;
constexpr int kMaxObject = (1 << 12) - 1;
constexpr int kMaxProvince = (1 << 13) - 1;

constexpr bool is_order(int value) {
    return value > 0 && (value & kOrderMark) != 0;
}

// 0 when the order does not fit.
constexpr int encode(const Order& o) {
    if (o.object < 0 || o.object > kMaxObject || o.province <= 0 || o.province > kMaxProvince) {
        return 0;
    }
    return kOrderMark | static_cast<int>(o.operation) << 28 | static_cast<int>(o.action) << 27 |
           static_cast<int>(o.target) << 25 | o.object << 13 | o.province;
}

// False when `value` is not an order encode() makes.
constexpr bool decode(int value, Order& out) {
    if (!is_order(value)) {
        return false;
    }
    out = {static_cast<Operation>(value >> 28 & 3), static_cast<Action>(value >> 27 & 1),
           static_cast<Target>(value >> 25 & 3), value >> 13 & kMaxObject, value & kMaxProvince};
    return out.province > 0;
}

// --- The cost -------------------------------------------------------------------------------------------

// What the administration costs with `percent` more, a sum of the engine (64-bit, never near its limit).
constexpr int64_t raised_cost(int64_t cost, int percent) {
    return cost > 0 && percent > 0 ? cost + cost * percent / 100 : cost;
}

// --- The effect -----------------------------------------------------------------------------------------

// The choices work in proportion to the administration spending: `effect` is 0-1000, 1000 = the slider at
// 100% and paid in full.
constexpr int kFullEffect = 1000;

// A chance between `plain`, without the choices, and `forced`, with them. Below 0 both mean "stays".
constexpr int weakened(int plain, int forced, int effect) {
    if (effect >= kFullEffect) {
        return forced;
    }
    if (effect <= 0 || (plain <= 0 && forced <= 0)) {
        return plain;
    }
    int64_t from = std::max(plain, 0);
    int64_t to = std::max(forced, 0);
    return static_cast<int>(from + (to - from) * effect / kFullEffect);
}

// The effect on what attracts, from that of the spending: 1 - (1 - effect)^3, so 25% spent is 57% and 50% is
// 87%. In a straight line attraction only showed near 100%: encouraged emigration multiplies the chance to leave
// and is strong at any spending, but attraction only redirects those who leave anyway.
constexpr int attraction(int effect) {
    int64_t missing = kFullEffect - std::clamp(effect, 0, kFullEffect);
    return static_cast<int>(kFullEffect - missing * missing * missing / (kFullEffect * kFullEffect));
}

// Whether a group of migrants follows the choices today: `effect` of every 1000 groups do. Decided per group
// and not by weakening the scores, whose sum over hundreds of other provinces would swamp the chosen ones.
// No random number is drawn: the same on every machine.
constexpr bool follows(int day, int origin, int culture, int type, int effect) {
    uint32_t h = 2166136261u;
    for (int part : {day, origin, culture, type}) {
        h = (h ^ static_cast<uint32_t>(part)) * 0x9E3779B1u;
        h ^= h >> 15;
    }
    h *= 0x85EBCA6Bu;
    h ^= h >> 13;
    return static_cast<int>(h % kFullEffect) < effect;
}

// --- The chance to leave --------------------------------------------------------------------------------

enum class Move { kInternal, kColonial, kAbroad }; // within the country, to its colonies, to another country

// What the choices of its country say about one pop.
struct Situation {
    bool province_emigrates = false; // its province encourages somebody's emigration
    bool sent = false;               // its province encourages its own
    bool sent_elsewhere = false;     // another province encourages the emigration of its group
    bool wanted_here = false;        // its province attracts it
    bool wanted_home = false;        // a province that is not colonial attracts it
    bool wanted_colony = false;      // a colonial province attracts it
};

// Thousandths, as the engine's chances. The weights of the Direct Immigration submod's pop_types.txt.
constexpr int kNever = -1000000;      // provinces the campaign does not name
constexpr int kInternalSent = 1500;   // the group told to go
constexpr int kInternalOther = -3000; // everybody else in that province
constexpr int kColonialSent = 2000;
constexpr int kColonialOther = -3500;
constexpr int kWrongWay = -5000; // the destination not chosen; leaving the country
constexpr int kPush = 2;         // its province_selector building: immigrant_push = 1.0, chance x (1 + 1.0)

// `chance`, of the pop types' scripts, with the choices applied. Below 0 the pop stays.
constexpr int leave_chance(int chance, Move move, const Situation& s) {
    if (!s.province_emigrates) {
        return s.wanted_here || s.sent_elsewhere ? kNever : chance;
    }
    if (s.wanted_here && !s.sent) {
        return kNever;
    }
    if (move == Move::kAbroad) {
        return chance + kWrongWay;
    }
    bool colonial = move == Move::kColonial;
    if (!s.sent) {
        return chance + (colonial ? kColonialOther : kInternalOther);
    }
    // To the colonies only when one of them attracts the group; at home unless only colonies do.
    bool this_way = colonial ? s.wanted_colony : s.wanted_home || !s.wanted_colony;
    if (!this_way) {
        return chance + kWrongWay;
    }
    int raised = chance + (colonial ? kColonialSent : kInternalSent);
    return raised > 0 ? raised * kPush : raised;
}

// --- The pull of a province ----------------------------------------------------------------------------

constexpr int kPullNumerator = 5; // its immigrator building: immigrant_attract = 1.5, score x (1 + 1.5)
constexpr int kPullDenominator = 2;
constexpr int kMaxPull = 2000000; // the engine adds the scores of a country's provinces in 32 bits

// The score of a province for one group of migrants. `plain` is the score its pop type starts from: a
// province that attracts the group is not marked down for its terrain, climate or unemployment.
constexpr int pull(int score, int plain, bool attracts, bool sends_away, bool attracted_elsewhere) {
    if (attracts) {
        int64_t raised =
            static_cast<int64_t>(std::max({score, plain, 1})) * kPullNumerator / kPullDenominator;
        return static_cast<int>(std::min<int64_t>(raised, kMaxPull));
    }
    return sends_away || attracted_elsewhere ? std::min(score, 0) : score;
}

} // namespace se::features::immigration
