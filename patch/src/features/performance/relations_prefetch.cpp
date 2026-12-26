#include "features/performance/relations_prefetch.h"

#include <windows.h>
#include <xmmintrin.h>

#include <cstdint>
#include <vector>

#include "features/performance/ai_target_scan.h"
#include "features/performance/lender_search.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// v2game.exe 3.04 (docs/re/systems/performance.md). Each scan iterates the other countries that have
// provinces and reads `self+0xBE8[other]`, the relation object of the pair; the samples sit right after the
// first read of that object:
//
//   Country_Recalculate (0x00515490, stdcall 1)      from Country_PrePass, CALL at 0x005089DB
//       reads rel +0x08 +0x0C +0x20 +0x24 +0x28 +0x34 +0x38 +0x70; stall after CMP [rel+0x20] (0x00515FCB)
//   FUN_00522CF0 (stdcall 2, market capacity)          from Market_AddRealDemand, CALL at 0x00487483
//       reads rel +0x34; stall after CMP [rel+0x34] (0x00522E23); left alone when fast_lender_search is on,
//       which does not read the relations
//   CountryRelation_DailyPurge (0x0092E290, stdcall 1) from Country_DailyUpdate's pair loop, CALL at
//   0x0050AC44
//       top level reads rel +0x50 +0xA8 +0x2C +0x30 +0x28 +0x20 only; every other access is inside a
//       branch taken when one of them is non-zero, so with all six zero the call does nothing
//
// The thunks keep every register, the flags and XMM0-7 (CP_SAVE_ALL: the game is built with
// whole-program optimisation and its callers may rely on more than the documented convention, and the
// helpers below run vector and prefetch code that uses SSE), do their work, and then jump to the
// original function with the stack exactly as the caller left it.

namespace cp::features {

namespace {

constexpr uint32_t kCountryManagerPtrRva = game::kCountryManagerPtrRva;  // +0 count, +4 CCountry* array
constexpr uint32_t kCountryIndex = game::kCountryIndex;
constexpr uint32_t kCountryProvincesBegin = game::kCountryProvinces;
constexpr uint32_t kCountryProvincesEnd = game::kCountryProvincesEnd;
constexpr uint32_t kCountryRelations = game::kCountryRelations;

constexpr uint32_t kRecalcCallRva = 0x1089DB;
constexpr uint32_t kRecalcRva = 0x115490;
constexpr uint32_t kMarketCallRva = 0x087483;
constexpr uint32_t kMarketRva = 0x122CF0;
constexpr uint32_t kPurgeCallRva = 0x10AC44;
constexpr uint32_t kPurgeRva = 0x52E290;

uintptr_t g_recalc = 0;
uintptr_t g_market = 0;
uintptr_t g_purge = 0;
uintptr_t g_country_manager_slot = 0;
// prefetch_relations installed (prefetch_all_relations is a no-op otherwise)
bool g_relations_enabled = false;
uintptr_t g_purge_self = 0;  // country whose relations the purge loop last prefetched
uint8_t g_skip_purge = 0;

template <typename T>
inline T read(uintptr_t at) {
    return *reinterpret_cast<const T*>(at);
}

// The countries the scans visit, split once per game day instead of testing every tag's provinces on
// every call. A country that gains or loses its provinces during the day is prefetched by yesterday's
// list until the next day: prefetching never changes results, only which lines are warm.
struct CountryLists {
    std::vector<uint32_t> live;  // country index (+0x20) of every tag with provinces
    std::vector<uint32_t> dead;  // index != 0, no provinces
    std::vector<uint32_t> all;   // index of every tag 1..count-1 (the AI target scan's loop)
    int32_t date = -1;
    int32_t count = -1;
};
CountryLists g_lists;

const CountryLists* country_lists() {
    uintptr_t manager = read<uint32_t>(g_country_manager_slot);
    uintptr_t world = game::world();
    if (!manager || !world) {
        return nullptr;
    }
    int32_t countries = read<int32_t>(manager);
    int32_t date = game::day(world);
    if (date == g_lists.date && countries == g_lists.count) {
        return &g_lists;
    }
    g_lists.live.clear();
    g_lists.dead.clear();
    g_lists.all.clear();
    uintptr_t array = read<uint32_t>(manager + 4);
    for (int32_t i = 0; i < countries; i++) {
        uintptr_t other = read<uint32_t>(array + i * 4);
        if (!other) {
            continue;
        }
        uint32_t index = read<uint32_t>(other + kCountryIndex);
        bool has_provinces =
            read<uint32_t>(other + kCountryProvincesEnd) != read<uint32_t>(other + kCountryProvincesBegin);
        if (i >= 1) {
            g_lists.all.push_back(index);
        }
        if (has_provinces) {
            g_lists.live.push_back(index);
        } else if (index != 0) {
            g_lists.dead.push_back(index);
        }
    }
    g_lists.date = date;
    g_lists.count = countries;
    return &g_lists;
}

inline void prefetch_list(uintptr_t relations, const std::vector<uint32_t>& indices, const uint32_t* offsets,
                          int count) {
    for (uint32_t index : indices) {
        uintptr_t rel = read<uint32_t>(relations + index * 4);
        for (int k = 0; k < count; k++) {
            _mm_prefetch(reinterpret_cast<const char*>(rel + offsets[k]), _MM_HINT_T0);
        }
    }
}

// Prefetches, for every other country with provinces, the cache lines of `country`'s relation with it
// that hold the given offsets. Prefetching never faults, so a stale pointer costs nothing.
void prefetch_relations(uintptr_t country, const uint32_t* offsets, int count) {
    const CountryLists* lists = country_lists();
    uintptr_t relations = country ? read<uint32_t>(country + kCountryRelations) : 0;
    if (lists && relations) {
        prefetch_list(relations, lists->live, offsets, count);
    }
}

constexpr uint32_t kRecalcOffsets[] = {0x00, 0x2C, 0x38, 0x70};  // +0x2C: Country_PrePass loop at 0x00508DEB
constexpr uint32_t kMarketOffsets[] = {0x34};
constexpr uint32_t kPurgeOffsets[] = {0x20, 0x50, 0xA8};

// Country_PrePass's loop at 0x00508DA7 reads relation +0x2C for every tag with an index, provinces or not
// (its body is data-dependent, so dead tags cannot be skipped). prefetch_relations only covers countries
// with provinces; this covers the rest for that one field.
void prefetch_dead_relations(uintptr_t country, uint32_t offset) {
    const CountryLists* lists = country_lists();
    uintptr_t relations = country ? read<uint32_t>(country + kCountryRelations) : 0;
    if (lists && relations) {
        prefetch_list(relations, lists->dead, &offset, 1);
    }
}

void __stdcall before_recalc(uintptr_t country) {
    prefetch_relations(country, kRecalcOffsets, 4);
    prefetch_dead_relations(country, 0x2C);
}
void __stdcall before_market(uintptr_t country) { prefetch_relations(country, kMarketOffsets, 1); }

// Returns 1 when the purge of `rel` would do nothing.
uint8_t __stdcall before_purge(uintptr_t rel, uintptr_t self) {
    if (!rel) {
        return 0;
    }
    if (self != g_purge_self) {
        g_purge_self = self;
        prefetch_relations(self, kPurgeOffsets, 3);
    }
    return read<uint32_t>(rel + 0x50) == 0 && read<uint32_t>(rel + 0xA8) == 0 &&
           read<uint32_t>(rel + 0x2C) == 0 && read<uint32_t>(rel + 0x30) == 0 &&
           read<uint32_t>(rel + 0x28) == 0 && read<uint32_t>(rel + 0x20) == 0;
}

// Stack at entry: [ret][arg1][arg2]. After CP_SAVE_ALL (CP_SAVED_ALL_BYTES = 164) arg1 is at
// [esp + 168] and arg2 at [esp + 172].
__declspec(naked) void recalc_thunk() {
    CP_SAVE_ALL
    __asm {
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 4]   ; country
        call before_recalc
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_recalc]
}

// Stack at entry: [ret][country][arg2]; country at [esp + 168] after CP_SAVE_ALL.
__declspec(naked) void market_thunk() {
    CP_SAVE_ALL
    __asm {
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 4]   ; country
        call before_market
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_market]
}

// In Country_DailyUpdate's pair loop EBX is the country being updated (`MOV EAX,[EBX+0xBE8]`).
// Stack at entry: [ret][rel]; after CP_SAVE_ALL rel is at [esp + 168], and at [esp + 172] once EBX
// has been pushed for before_purge's second argument. On the skip path EAX is left as at entry:
// CountryRelation_DailyPurge is void (docs/re/decomp), so the caller reads nothing from it.
__declspec(naked) void purge_thunk() {
    CP_SAVE_ALL
    __asm {
        push ebx                                        ; self
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 8]   ; rel (moved by the push above)
        call before_purge
        mov byte ptr [g_skip_purge], al
    }
    CP_RESTORE_ALL
    __asm {
        cmp byte ptr [g_skip_purge], 0
        jne skip
        jmp dword ptr [g_purge]
    skip:
        ret 4                           ; stdcall, as the original
    }
}

// FUN_0052FCD0 (stdcall 2, RET 8), called once per country from Country_DailyUpdate (CALL at 0x0050B6B9,
// args: country, 0): for every country of world+0xADC with provinces other than self it reads
// `other+0x1580[self]` (8 bytes): one miss on the other country's array per pair (stall at 0x00530388).
// Two passes: the array pointers' lines, then the elements.
constexpr uint32_t kPairCallRva = 0x10B6B9;
constexpr uint32_t kPairRva = 0x12FCD0;
// vector<CCountry*> walked by FUN_0052FCD0 and FUN_00522CF0
constexpr uint32_t kWorldLiving = game::kWorldLiving;
constexpr uint32_t kCountryPairArray = 0x1580;

uintptr_t g_pair = 0;

void __stdcall before_pair(uintptr_t country) {
    uintptr_t world = game::world();
    if (!world || !country) {
        return;
    }
    uint32_t self = read<uint32_t>(country + kCountryIndex);
    uintptr_t begin = read<uint32_t>(world + kWorldLiving), end = read<uint32_t>(world + kWorldLiving + 4);
    for (uintptr_t it = begin; it < end; it += 4) {
        _mm_prefetch(reinterpret_cast<const char*>(read<uint32_t>(it) + kCountryPairArray), _MM_HINT_T0);
    }
    for (uintptr_t it = begin; it < end; it += 4) {
        uintptr_t other = read<uint32_t>(it);
        _mm_prefetch(reinterpret_cast<const char*>(read<uint32_t>(other + kCountryPairArray) + self * 8),
                     _MM_HINT_T0);
    }
}

// Stack at entry: [ret][country][0]; country at [esp + 168] after CP_SAVE_ALL.
__declspec(naked) void pair_thunk() {
    CP_SAVE_ALL
    __asm {
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 4]   ; country
        call before_pair
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_pair]
}

// AI target scan: FUN_0084B0F0 (thiscall, AI object in ECX, its country index at +0x38) is
// reached only through vtable slot 0x00E2773C, once per AI country per day from the AI job queue. It loops
// over every country (index 1..count, provinces or not) and tests `CMP [self+0xBE8[other] + 0x34], 0`;
// its samples sit right after that read (0x0084B29D). Later, rarely, it reads +0x3C.
constexpr uint32_t kAiScanSlotRva = 0xA2773C;
constexpr uint32_t kAiScanRva = 0x44B0F0;
constexpr uint32_t kAiCountryIndex = game::kAiCountryJobCountry;

uintptr_t g_ai_scan = 0;

void __stdcall before_ai_scan(uintptr_t ai) {
    uintptr_t manager = read<uint32_t>(g_country_manager_slot);
    const CountryLists* lists = country_lists();
    if (!manager || !ai || !lists) {
        return;
    }
    int countries = read<int32_t>(manager);
    int self_index = read<int32_t>(ai + kAiCountryIndex);
    if (self_index <= 0 || self_index >= countries) {
        return;
    }
    uintptr_t self = read<uint32_t>(read<uint32_t>(manager + 4) + self_index * 4);
    uintptr_t relations = self ? read<uint32_t>(self + kCountryRelations) : 0;
    if (relations) {
        constexpr uint32_t kOffset = 0x34;
        prefetch_list(relations, lists->all, &kOffset, 1);
    }
}

// Stack at entry: [ret] (thiscall, the AI object in ECX, nothing on the stack); ECX is still the
// entry value after CP_SAVE_ALL.
__declspec(naked) void ai_scan_thunk() {
    CP_SAVE_ALL
    __asm {
        push ecx                                        ; ai
        call before_ai_scan
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_ai_scan]
}

}  // namespace

void install_relations_prefetch(const Config& config) {
    if (!config.prefetch_relations) {
        logf("prefetch_relations: disabled");
        return;
    }
    g_country_manager_slot = hooks::exe_addr(kCountryManagerPtrRva);
    g_recalc = hooks::exe_addr(kRecalcRva);
    g_market = hooks::exe_addr(kMarketRva);
    g_purge = hooks::exe_addr(kPurgeRva);
    g_pair = hooks::exe_addr(kPairRva);
    struct Site {
        uint32_t call_rva;
        uintptr_t target;
        void (*thunk)();
        const char* name;
    } sites[] = {
        {kRecalcCallRva, g_recalc, &recalc_thunk, "Country_Recalculate"},
        {kMarketCallRva, g_market, &market_thunk, "market capacity (FUN_00522CF0)"},
        {kPurgeCallRva, g_purge, &purge_thunk, "CountryRelation_DailyPurge"},
        {kPairCallRva, g_pair, &pair_thunk, "country pair array (FUN_0052FCD0)"},
    };
    int active = 0, wanted = 0;
    for (const Site& s : sites) {
        if (s.call_rva == kMarketCallRva && lender_search_active()) {
            continue;
        }
        wanted++;
        if (hooks::redirect_call(hooks::exe_addr(s.call_rva), s.target,
                                 reinterpret_cast<uintptr_t>(s.thunk))) {
            active++;
        } else {
            logf("prefetch_relations: call site %08X (%s) not recognised or already hooked, skipped",
                 hooks::listing_va(s.call_rva), s.name);
        }
    }
    if (active == 0) {
        log_off("prefetch_relations: off (every site taken)");
        return;  // g_relations_enabled stays false: country_prepass's dead-tag prefetch is a no-op too
    }
    g_relations_enabled = true;
    logf("prefetch_relations: active on %d of %d country-pair scans", active, wanted);
}

void install_ai_relations_prefetch(const Config& config) {
    if (!config.prefetch_ai_relations) {
        logf("prefetch_ai_relations: disabled");
        return;
    }
    if (ai_target_scan_active()) {
        logf("prefetch_ai_relations: not needed, fast_ai_target_scan does not read the relations");
        return;
    }
    g_country_manager_slot = hooks::exe_addr(kCountryManagerPtrRva);
    g_ai_scan = hooks::exe_addr(kAiScanRva);
    if (!hooks::replace_pointer(hooks::exe_addr(kAiScanSlotRva), g_ai_scan,
                                reinterpret_cast<uintptr_t>(&ai_scan_thunk))) {
        log_off("prefetch_ai_relations: vtable slot %08X not recognised or already hooked, feature off",
             hooks::listing_va(kAiScanSlotRva));
        return;
    }
    logf("prefetch_ai_relations: active, relations prefetched before each AI country's daily target scan");
}

void prefetch_all_relations(uintptr_t country, const uint32_t* offsets, int count) {
    const CountryLists* lists = g_relations_enabled ? country_lists() : nullptr;
    uintptr_t relations = lists && country ? read<uint32_t>(country + kCountryRelations) : 0;
    if (relations) {
        prefetch_list(relations, lists->all, offsets, count);
    }
}

}  // namespace cp::features
