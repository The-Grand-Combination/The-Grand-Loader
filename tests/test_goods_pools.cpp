#include "features/performance/goods_pool_loops.h"
#include "goods_pool_cases.h"
#include "test.h"

// The loops of fast_goods_pools against the game's loops written out in C++.

namespace {

int g_count = 53;

// Stands in for the game's push_back (EDI = vector, EAX = value): appends, and leaves nothing in the
// registers a function may change.
__declspec(naked) void push_back() {
    // clang-format off
    __asm {
        mov ecx, [edi + 4]
        mov edx, [eax]
        mov [ecx], edx
        mov edx, [eax + 4]
        mov [ecx + 4], edx
        add dword ptr [edi + 4], 8
        pcmpeqb xmm0, xmm0
        pcmpeqb xmm1, xmm1
        mov eax, -1
        mov ecx, -1
        mov edx, -1
        ret
    }
    // clang-format on
}

int64_t scaled(int64_t a, int64_t b) {
    return static_cast<int64_t>(static_cast<uint64_t>(a) * static_cast<uint64_t>(b)) >> 15;
}
int64_t plus(int64_t a, int64_t b) {
    return static_cast<int64_t>(static_cast<uint64_t>(a) + static_cast<uint64_t>(b));
}

// dst += what `term` makes of each good of src, a missing good appended.
template <class Term> void reference_add(goods::Pool& dst, const goods::Pool& src, Term term) {
    for (int good = 0; good < g_count; good++) {
        if (src.slots[good] == 0) {
            continue;
        }
        int64_t value = term(src.values[src.slots[good]]);
        if (dst.slots[good] == 0) {
            dst.slots[good] = static_cast<uint8_t>(dst.end - dst.begin);
            *dst.end++ = value;
        } else {
            dst.values[dst.slots[good]] = plus(dst.values[dst.slots[good]], value);
        }
    }
}

struct Case {
    goods::Pool a, b, expected;
};

// Runs `check_one` on random pools for several numbers of goods, the edges of the 16-byte blocks included.
template <class Check> void for_each_case(Check check_one) {
    cp::features::g_goods_count = &g_count;
    cp::features::g_goods_push_back = reinterpret_cast<uintptr_t>(&push_back);
    std::mt19937 rng(20261225);
    static Case c;
    bool ok = true;
    for (int count : {0, 1, 15, 16, 17, 32, 48, 53, 63, 64}) {
        g_count = count;
        for (int i = 0; i < 2000; i++) {
            goods::fill(c.a, rng, count);
            goods::fill(c.b, rng, count);
            goods::copy(c.expected, c.a);
            ok = check_one(c, rng) && ok;
        }
    }
    CHECK(ok);
}

} // namespace

TEST(goods_subtract_matches) {
    for_each_case([](Case& c, std::mt19937&) {
        reference_add(c.expected, c.b,
                      [](int64_t v) { return static_cast<int64_t>(0 - static_cast<uint64_t>(v)); });
        goods::Result r =
            goods::call(&cp::features::goods_subtract, 0, goods::address(&c.a), {goods::address(&c.b)});
        return r.kept && r.eax == goods::address(&c.a) && goods::same(c.a, c.expected);
    });
}

TEST(goods_add_matches) {
    for_each_case([](Case& c, std::mt19937&) {
        reference_add(c.expected, c.b, [](int64_t v) { return v; });
        goods::Result r =
            goods::call(&cp::features::goods_add, 0, goods::address(&c.a), {goods::address(&c.b)});
        return r.kept && r.eax == goods::address(&c.a) && goods::same(c.a, c.expected);
    });
}

TEST(goods_add_scaled_matches) {
    for_each_case([](Case& c, std::mt19937& rng) {
        int64_t factor = goods::random_value(rng);
        reference_add(c.expected, c.b, [factor](int64_t v) { return scaled(v, factor); });
        goods::Result r = goods::call(&cp::features::goods_add_scaled, 0, 0,
                                      {goods::address(&c.a), goods::address(&c.b),
                                       static_cast<uint32_t>(factor), static_cast<uint32_t>(factor >> 32)});
        return r.kept && goods::same(c.a, c.expected);
    });
}

TEST(goods_dot_matches) {
    for_each_case([](Case& c, std::mt19937&) {
        int64_t expected = 0;
        for (int good = 0; good < g_count; good++) {
            if (c.a.slots[good] != 0) {
                expected = plus(expected, scaled(c.a.values[c.a.slots[good]], c.b.values[c.b.slots[good]]));
            }
        }
        int64_t out = -1;
        goods::Result r = goods::call(&cp::features::goods_dot, 0, goods::address(&out),
                                      {goods::address(&c.a), goods::address(&c.b)});
        return r.kept && r.eax == goods::address(&out) && out == expected && goods::same(c.a, c.expected);
    });
}

TEST(goods_clamp_matches) {
    for_each_case([](Case& c, std::mt19937&) {
        bool changed = false;
        for (int good = 0; good < g_count; good++) {
            int64_t limit = c.b.values[c.b.slots[good]];
            if (c.a.slots[good] != 0 && limit < c.expected.values[c.a.slots[good]]) {
                c.expected.values[c.a.slots[good]] = limit;
                changed = true;
            }
        }
        goods::Result r =
            goods::call(&cp::features::goods_clamp, goods::address(&c.b), 0, {goods::address(&c.a)});
        return r.kept && (r.eax & 0xFF) == (changed ? 1u : 0u) && goods::same(c.a, c.expected);
    });
}
