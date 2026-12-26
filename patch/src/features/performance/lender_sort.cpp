// fast_lender_sort: ordering the lenders of a loan reads each bank once.
//
// Country_TakeLoan (0x00522910) copies the list of living countries (world+0xADC) and sorts it by the money
// of their banks, richest first, every time a country borrows, also for each good it cannot pay in
// Market_AddRealDemand:
//
//   0x00522B24  CALL FUN_0054C7E0   std::sort(first, last, ideal = last - first, predicate), cdecl
//
// The predicate reads country+0xE88 (bank) and bank+0x10 (int64 money, 0 without a bank) of both countries
// in every comparison: with ~430 countries (GFM, 1830) the sort is 3.1 ms of a game day.
//
// The replacement reads the money once per country, runs the same algorithm on those pairs (lender_order.cpp)
// and writes the pointers back. When the list and all the money are the same as in the previous call, the
// previous order is the answer. At the call EDI, ESI and EBX are live and kept by any cdecl function; EAX, ECX
// and EDX are set again after it and no XMM register is.
//
// Same results: the same comparisons in the same order, integers only. Nothing changes the banks during the
// sort. Loans are taken on the game thread only, so the previous call's list needs no lock.

#include "features/performance/lender_sort.h"

#include <cstdint>
#include <cstring>

#include "features/performance/lender_order.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "log.h"

namespace cp::features {

namespace {

constexpr uint32_t kSortCallRva = 0x00122B24;
constexpr uint32_t kSortRva = 0x0014C7E0;
constexpr uint32_t kCountryBank = 0xE88;
constexpr uint32_t kBankMoney = 0x10;
constexpr int kMaxLenders = 1024;

using SortFn = void(__cdecl*)(uint32_t* first, uint32_t* last, int ideal, uint32_t predicate);
SortFn g_original = nullptr;

int g_count = 0; // of the previous call; 0 when there is none to reuse
Lender g_input[kMaxLenders];
Lender g_output[kMaxLenders];
Lender g_current[kMaxLenders];

void __cdecl sort_lenders(uint32_t* first, uint32_t* last, int ideal, uint32_t predicate) {
    int count = static_cast<int>(last - first);
    if (count < 2 || count > kMaxLenders || ideal != count) {
        g_original(first, last, ideal, predicate);
        return;
    }
    for (int i = 0; i < count; i++) {
        uint32_t bank = game::read32(first[i] + kCountryBank);
        int64_t money = bank ? *reinterpret_cast<const int64_t*>(bank + kBankMoney) : 0;
        g_current[i] = {money, first[i], 0};
    }
    size_t bytes = count * sizeof(Lender);
    if (count != g_count || std::memcmp(g_current, g_input, bytes) != 0) {
        std::memcpy(g_input, g_current, bytes);
        std::memcpy(g_output, g_current, bytes);
        g_count = count;
        if (!order_lenders(g_output, g_output + count)) {
            g_count = 0;
            g_original(first, last, ideal, predicate);
            return;
        }
    }
    for (int i = 0; i < count; i++) {
        first[i] = g_output[i].country;
    }
}

} // namespace

void install_lender_sort(const Config& config) {
    if (!config.fast_lender_sort) {
        logf("fast_lender_sort: disabled");
        return;
    }
    g_original = reinterpret_cast<SortFn>(hooks::exe_addr(kSortRva));
    if (!hooks::redirect_call(hooks::exe_addr(kSortCallRva), hooks::exe_addr(kSortRva),
                              reinterpret_cast<uintptr_t>(&sort_lenders))) {
        log_off("fast_lender_sort: site %08X not recognised, off", hooks::listing_va(kSortCallRva));
        return;
    }
    logf("fast_lender_sort: active, a loan's lenders are ordered with each bank read once");
}

} // namespace cp::features
