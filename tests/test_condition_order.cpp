#include "features/profilers/condition_order.h"

#include "test.h"

// What condition_profiler suggests from the outcomes it saw.

namespace {

using cp::features::conditions::Outcome;
using cp::features::conditions::add_outcome;
using cp::features::conditions::expected_cost;
using cp::features::conditions::suggest_order;

using Order = std::vector<uint8_t>;

bool near_to(double a, double b) { return a - b < 1e-9 && b - a < 1e-9; }

}  // namespace

TEST(condition_order_puts_the_one_that_fails_most_first) {
    // The third fails in 90 of 100 calls, the first in 10.
    std::vector<Outcome> seen{{0b100, 90}, {0b001, 10}};
    Order order = suggest_order(seen, {1.0, 1.0, 1.0}, 0);
    CHECK((order == Order{2, 0, 1}));
    CHECK(near_to(expected_cost(seen, {1.0, 1.0, 1.0}, {0, 1, 2}), 2.8));
    CHECK(near_to(expected_cost(seen, {1.0, 1.0, 1.0}, order), 1.1));
}

TEST(condition_order_weighs_the_cost) {
    // The second fails more often but is a hundred times dearer.
    std::vector<Outcome> seen{{0b10, 60}, {0b11, 30}, {0b00, 10}};
    CHECK((suggest_order(seen, {100.0, 1.0}, 0) == Order{1, 0}));
    CHECK((suggest_order(seen, {1.0, 100.0}, 0) == Order{0, 1}));
}

TEST(condition_order_counts_only_what_is_still_undecided) {
    // The second fails often, but only together with the first; the third catches the others.
    std::vector<Outcome> seen{{0b011, 80}, {0b001, 5}, {0b100, 15}};
    CHECK((suggest_order(seen, {1.0, 1.0, 1.0}, 0) == Order{0, 2, 1}));
}

TEST(condition_order_keeps_a_pinned_condition_behind) {
    std::vector<Outcome> seen{{0b10, 90}, {0b01, 10}};
    CHECK((suggest_order(seen, {1.0, 1.0}, 0) == Order{1, 0}));
    CHECK((suggest_order(seen, {1.0, 1.0}, 0b10) == Order{0, 1}));
}

TEST(condition_order_keeps_the_script_when_nothing_is_gained) {
    CHECK((suggest_order({}, {1.0, 2.0, 3.0}, 0) == Order{0, 1, 2}));
    CHECK((suggest_order({{0, 50}}, {3.0, 2.0, 1.0}, 0) == Order{0, 1, 2}));
}

TEST(condition_order_handles_the_largest_block) {
    std::vector<double> cost(cp::features::conditions::kMaxConditions, 1.0);
    Order order = suggest_order({{uint64_t{1} << 63, 5}}, cost, 0);
    CHECK(order.size() == 64);
    CHECK(order[0] == 63);
    CHECK(order[1] == 0);
}

TEST(condition_outcomes_stay_within_the_limit) {
    std::vector<Outcome> seen;
    add_outcome(seen, 1, 2, 0);
    add_outcome(seen, 1, 2, 0);
    add_outcome(seen, 2, 2, 0);
    add_outcome(seen, 4, 2, 0);  // takes the place of the one seen once
    CHECK(seen.size() == 2);
    CHECK(seen[0].decided == 1 && seen[0].count == 2);
    CHECK(seen[1].decided == 4 && seen[1].count == 1);
}
