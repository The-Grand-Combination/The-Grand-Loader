#include "features/performance/country_prepass.h"

#include <windows.h>

#include <cstdint>

#include "features/performance/pops_prefetch.h"
#include "features/performance/relations_prefetch.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// v2game.exe 3.04 (docs/re/systems/performance.md):
//
//   Country_PrePass (0x00508590) runs for every tag every day, alive or not. Early on it calls
//   FUN_0051FD10(country) (stdcall 1, RET 4, CALL at 0x0050861B), a per-country table reset; the call is
//   only used as a place to run the prefetches, and always goes on to the original.
//
//   Later in the same function, the loop at 0x00508DA7 reads relation +0x2C/+0x30 of the tag with every
//   tag (stall at 0x00508DEE). The relation prefetch before Country_Recalculate only runs for tags with
//   provinces (its call at 0x005089DB is skipped otherwise), so dead tags get it here. FUN_0050B9B0, also
//   called from Country_PrePass, walks the tag's pops (stall after [pop+0x27C] at 0x0050C089): they are
//   prefetched here too. Read-only: same results.
//
//   skip_clean_resets (removed 2026-12-24) skipped the reset when the tables already held the reset value.
//   Reading them to find out costs as much as writing them.

namespace cp::features {

namespace {

constexpr uint32_t kResetCallRva = 0x10861B;  // CALL FUN_0051FD10 in Country_PrePass
constexpr uint32_t kResetRva = 0x11FD10;      // FUN_0051FD10
constexpr uint32_t kDeadTagOffsets[] = {0x2C, 0x30};

uintptr_t g_reset = 0;

using game::read32;

void __stdcall before_reset(uintptr_t country) {
    if (!country) {
        return;
    }
    if (read32(country + game::kCountryProvincesEnd) == read32(country + game::kCountryProvinces)) {
        prefetch_all_relations(country, kDeadTagOffsets, 2);  // the dead tag's relation loop (0x00508DA7)
    } else {
        prefetch_country_pops(country);  // FUN_0050B9B0's pop walk
    }
}

// Stack at entry: [ret][country]; country at [esp + 168] after CP_SAVE_ALL. The restore puts the stack
// back as at entry before the jump to the original.
__declspec(naked) void reset_thunk() {
    CP_SAVE_ALL
    __asm {
        push dword ptr [esp + CP_SAVED_ALL_BYTES + 4]   ; country
        call before_reset
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_reset]
}

}  // namespace

void install_country_prepass(const Config& config) {
    if (!config.prefetch_relations && !config.prefetch_pops) {
        logf("country_prepass: disabled (prefetch_relations and prefetch_pops are off)");
        return;
    }
    g_reset = hooks::exe_addr(kResetRva);
    if (!hooks::expect_bytes(g_reset, "\x55\x8B\xEC\x6A\xFF", 5) ||
        !hooks::redirect_call(hooks::exe_addr(kResetCallRva), g_reset,
                              reinterpret_cast<uintptr_t>(&reset_thunk))) {
        log_off("country_prepass: call site %08X not recognised or already hooked, off",
                hooks::listing_va(kResetCallRva));
        return;
    }
    logf("country_prepass: active, dead-tag relations (prefetch_relations) and pops (prefetch_pops) "
         "prefetched before Country_PrePass's loops");
}

}  // namespace cp::features
