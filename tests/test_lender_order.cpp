#include "features/performance/lender_order.h"

#include <algorithm>
#include <cstdint>
#include <vector>

#include "test.h"

// The order fast_lender_sort gives to lenders, ties included.

namespace {

using cp::features::Lender;

// A fixed generator: the expected order below depends on it.
struct Lcg {
    uint32_t state;
    uint32_t next(uint32_t n) {
        state = state * 1664525u + 1013904223u;
        return (state >> 8) % n;
    }
};

std::vector<Lender> lenders(int count, uint32_t amounts, uint32_t seed) {
    Lcg random{seed};
    std::vector<Lender> list;
    for (int i = 0; i < count; i++) {
        list.push_back({static_cast<int64_t>(random.next(amounts)) - 2, static_cast<uint32_t>(i), 0});
    }
    return list;
}

bool richest_first(const std::vector<Lender>& list) {
    return std::is_sorted(list.begin(), list.end(),
                          [](const Lender& a, const Lender& b) { return a.money > b.money; });
}

} // namespace

TEST(lenders_are_ordered_and_kept) {
    bool ok = true;
    for (int count : {0, 1, 2, 31, 32, 33, 40, 41, 42, 100, 430, 1024}) {
        for (uint32_t amounts : {1u, 3u, 50u, 1000000u}) {
            std::vector<Lender> list = lenders(count, amounts, count + amounts);
            std::vector<int64_t> money;
            for (const Lender& l : list) {
                money.push_back(l.money);
            }
            ok = cp::features::order_lenders(list.data(), list.data() + count) && richest_first(list) && ok;
            std::vector<bool> seen(count);
            for (const Lender& l : list) {
                ok = ok && !seen[l.country] && money[l.country] == l.money;
                seen[l.country] = true;
            }
        }
    }
    CHECK(ok);
}

// Where equal amounts end is part of the result (multiplayer): a hash of the order of 430 lenders with few
// distinct amounts, taken when the algorithm was compared with the exe's own sort (2026-12-26).
TEST(lender_ties_end_where_the_game_puts_them) {
    uint32_t hash = 2166136261u;
    for (uint32_t amounts : {1u, 3u, 50u}) {
        std::vector<Lender> list = lenders(430, amounts, 7);
        CHECK(cp::features::order_lenders(list.data(), list.data() + list.size()));
        for (const Lender& l : list) {
            hash = (hash ^ l.country) * 16777619u;
        }
    }
    CHECK(hash == 2077435338u);
}
