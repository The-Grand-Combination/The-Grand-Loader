// fast_goods_pools: the arithmetic on goods pools visits only the goods a pool holds.
//
// A CGoodsPool is sparse: +0x08 has one byte per good, its slot in the vector<int64> at +0x48, 0 when the
// good is not in the pool. The game's loops test those bytes one by one for every good (53 in TGC), with a
// branch each that is hard to predict. Sampled 1836-1844, five of them take ~6.8 ms of a game day plus the
// 64-bit multiplications they call:
//
//   0x0047DCA0  Stockpile_SubtractArtisanFactory  dst -= src                 ESI = dst, stack src
//   0x0047DC20  Buffer_AccumulateIndexedValue     dst += src                 ESI = dst, stack src
//   0x0047E220  GoodsPool_AddScaled               dst += src * factor >> 15  stack dst, src, factor
//   0x0047E3E0  ScaledDotProduct                  *out = sum(a * b >> 15)    ESI = out, stack a, b
//   0x0047E040  GoodsPool_ClampTo                 pool = min(pool, limit)    EAX = limit, stack pool
//
// Each is replaced as a whole by a jump at its first instruction, so every caller and register convention
// stays (goods_pool_loops.cpp). The replacement compares 16 bytes with zero at once (SSE2) and visits the
// others.
//
// Same results: the same goods in the same ascending order (it decides the slot of a good appended to dst),
// the same 64-bit integer arithmetic, and a missing good is appended by the game's own push_back
// (FUN_00423920), from the game's heap. No floating point, no random numbers.

#include "features/performance/goods_pools.h"

#include <iterator>

#include "features/performance/goods_pool_loops.h"
#include "hooks/memory.h"
#include "log.h"

namespace cp::features {

namespace {

constexpr uint32_t kGoodsCountRva = 0x00E587F4; // g_goodsCount 0x012587F4
constexpr uint32_t kPushBackRva = 0x00023920;   // FUN_00423920
constexpr unsigned char kPushBackBytes[] = {0x56, 0x8B, 0xF0, 0x8B, 0x47, 0x04};

// The first bytes of each function. The rest of it is never reached again, so the jump may cut its last
// instruction (0x0047DC24 MOV EAX,[g_goodsCount], whose operand is relocated and cannot be compared).
constexpr unsigned char kSubtractBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14};
constexpr unsigned char kAddBytes[] = {0x55, 0x8B, 0xEC, 0x51, 0xA1};
constexpr unsigned char kAddScaledBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x14};
constexpr unsigned char kDotBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
constexpr unsigned char kClampBytes[] = {0x55, 0x8B, 0xEC, 0x51, 0x57};

struct Loop {
    uint32_t rva;
    const unsigned char* bytes;
    size_t size;
    void (*replacement)();
};
constexpr Loop kLoops[] = {
    {0x0007DCA0, kSubtractBytes, sizeof(kSubtractBytes), &goods_subtract},
    {0x0007DC20, kAddBytes, sizeof(kAddBytes), &goods_add},
    {0x0007E220, kAddScaledBytes, sizeof(kAddScaledBytes), &goods_add_scaled},
    {0x0007E3E0, kDotBytes, sizeof(kDotBytes), &goods_dot},
    {0x0007E040, kClampBytes, sizeof(kClampBytes), &goods_clamp},
};

} // namespace

void install_goods_pools(const Config& config) {
    if (!config.fast_goods_pools) {
        logf("fast_goods_pools: disabled");
        return;
    }
    g_goods_count = reinterpret_cast<const int*>(hooks::exe_addr(kGoodsCountRva));
    g_goods_push_back = hooks::exe_addr(kPushBackRva);
    if (!hooks::expect_bytes(g_goods_push_back, kPushBackBytes, sizeof(kPushBackBytes))) {
        log_off("fast_goods_pools: site %08X not recognised, off", hooks::listing_va(kPushBackRva));
        return;
    }
    int active = 0;
    for (const Loop& loop : kLoops) {
        if (hooks::jump_hook(hooks::exe_addr(loop.rva), loop.bytes, loop.size,
                             reinterpret_cast<uintptr_t>(loop.replacement))) {
            active++;
        } else {
            logf("fast_goods_pools: site %08X not recognised, skipped", hooks::listing_va(loop.rva));
        }
    }
    if (active == 0) {
        log_off("fast_goods_pools: off (no site recognised)");
        return;
    }
    logf("fast_goods_pools: active on %d of %zu loops over goods pools", active, std::size(kLoops));
}

} // namespace cp::features
