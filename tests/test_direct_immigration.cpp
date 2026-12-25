#include "features/immigration/label.h"
#include "features/immigration/rules.h"
#include "test.h"

using se::features::culture_label;
using se::features::search_form;
using se::features::without_colours;

TEST(culture_labels_are_the_first_letter) {
    CHECK(culture_label("North German") == "N");
    CHECK(culture_label("\xA7YSwiss\xA7!") == "S");
    CHECK(culture_label("").empty());
}

TEST(searches_ignore_case_and_accents) {
    CHECK(search_form("Qu\xE9"
                      "b\xE9"
                      "cois") == "quebecois");
    CHECK(search_form("\xC5land \xD6st") == "aland ost");
    CHECK(search_form("\xA7YSerb\xA7!") == "serb");
}

TEST(colour_codes_are_dropped) {
    CHECK(without_colours("\xA7YSwiss\xA7!") == "Swiss");
    CHECK(without_colours("Swiss\xA7") == "Swiss");
}

using namespace se::features::immigration;

TEST(orders_survive_the_command) {
    for (int operation = 0; operation < 4; ++operation) {
        for (int action = 0; action < 2; ++action) {
            for (int target = 0; target < 4; ++target) {
                for (int object : {0, 1, 300, kMaxObject}) {
                    for (int province : {1, 2700, kMaxProvince}) {
                        Order in{static_cast<Operation>(operation), static_cast<Action>(action),
                                 static_cast<Target>(target), object, province};
                        Order out{};
                        int value = encode(in);
                        CHECK(value > 0 && is_order(value) && decode(value, out));
                        CHECK(out.operation == in.operation && out.action == in.action &&
                              out.target == in.target && out.object == object && out.province == province);
                    }
                }
            }
        }
    }
    Order out{};
    CHECK(!is_order(kMaxProvince) && !decode(3000, out) && !decode(-1, out)); // a real province transfer
    CHECK(encode({Operation::kAdd, Action::kAttract, Target::kCulture, kMaxObject + 1, 5}) == 0);
    CHECK(encode({Operation::kAdd, Action::kAttract, Target::kCulture, 1, 0}) == 0);
}

TEST(chances_follow_the_choices) {
    Situation none;
    CHECK(leave_chance(70, Move::kInternal, none) == 70);

    Situation sent;
    sent.province_emigrates = sent.sent = true;
    CHECK(leave_chance(100, Move::kInternal, sent) == (100 + kInternalSent) * kPush);
    CHECK(leave_chance(100, Move::kColonial, sent) < 0); // no colony attracts them
    CHECK(leave_chance(100, Move::kAbroad, sent) < 0);
    sent.wanted_colony = true;
    CHECK(leave_chance(100, Move::kInternal, sent) < 0);
    CHECK(leave_chance(100, Move::kColonial, sent) == (100 + kColonialSent) * kPush);
    sent.wanted_home = true;
    CHECK(leave_chance(100, Move::kInternal, sent) > 0);

    Situation other;
    other.province_emigrates = true;
    CHECK(leave_chance(100, Move::kInternal, other) == 100 + kInternalOther);

    Situation elsewhere;
    elsewhere.sent_elsewhere = true;
    CHECK(leave_chance(100, Move::kInternal, elsewhere) == kNever);
    Situation wanted;
    wanted.wanted_here = true;
    CHECK(leave_chance(100, Move::kAbroad, wanted) == kNever);
}

TEST(migrants_go_where_they_are_attracted) {
    CHECK(pull(500, 1000, false, false, false) == 500);
    CHECK(pull(4000, 1000, true, false, true) == 10000);
    CHECK(pull(0, 1000, true, false, false) == 2500); // not marked down for its terrain
    CHECK(pull(0, 0, true, false, false) > 0);
    CHECK(pull(500, 1000, false, false, true) == 0);
    CHECK(pull(500, 1000, false, true, false) == 0);
    CHECK(pull(-10000, 1000, false, false, true) == -10000); // excluded by the engine stays excluded
    CHECK(pull(2000000000, 1000, true, false, false) == kMaxPull);
}

TEST(choices_raise_the_administration_cost) {
    CHECK(raised_cost(1000000, 0) == 1000000);
    CHECK(raised_cost(1000000, 20) == 1200000);
    CHECK(raised_cost(1000000, 5 * 20) == 2000000);
    CHECK(raised_cost(0, 20) == 0);
}

TEST(the_effect_follows_the_spending) {
    CHECK(weakened(100, 3200, 1000) == 3200);
    CHECK(weakened(100, 3200, 500) == 1650);
    CHECK(weakened(100, 3200, 0) == 100);
    CHECK(weakened(100, kNever, 1000) == kNever);
    CHECK(weakened(100, kNever, 500) == 50); // half as likely, not never
    CHECK(weakened(-20, kNever, 500) == -20);
    CHECK(attraction(0) == 0);
    CHECK(attraction(250) == 579);
    CHECK(attraction(500) == 875);
    CHECK(attraction(kFullEffect) == kFullEffect);
    CHECK(attraction(-5) == 0);
    int directed[3] = {};
    for (int day = 0; day < 100; ++day) {
        for (int origin = 1; origin <= 100; ++origin) {
            directed[0] += follows(day, origin, 7, 3, 0);
            directed[1] += follows(day, origin, 7, 3, 300);
            directed[2] += follows(day, origin, 7, 3, kFullEffect);
        }
    }
    CHECK(directed[0] == 0);
    CHECK(directed[1] > 2800 && directed[1] < 3200);
    CHECK(directed[2] == 10000);
}
