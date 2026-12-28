#include "features/multiplayer/world_rng.h"

#include <cstdint>

#include "game/world.h"
#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04 (docs/re/systems/multiplayer.md, "Random number generators"):
//
//   AI_DailyRoll (0x0085CF10), from Country_DailyUpdate for every country with provinces, human or AI:
//   0x0085CFB5  MOV EAX,[g_world]
//   0x0085CFBA  ADD EAX,0xB4         the world's own MT19937
//   0x0085CFBF  CALL Rng_Next        state in EAX, draw returned in EAX; ECX and EDX are clobbered
//
//   World_ctor seeds world+0xB4 from the clock and the save does not carry it, so no two machines share it.
//   This roll decides whether the country runs AI_DailyUpdate today, which changes state on every machine.
//
// The CALL goes to a thunk that draws from the global generator and counts the draw, exactly like the other
// draws of DayTick: same position on every machine, and covered by the game's own daily check.
//
// The other nineteen calls of Rng_Next on world+0xB4 are left alone. Every path to them starts in an AI object
// (CCountry+0x208, created on the host only), in the host's AI frame jobs or in an open dialog or tooltip; none
// is reached from DayTick. What they decide travels as commands. A generator that differs per machine is right
// for them, and the shared one is wrong: AI objects are also created while a command runs (CStartAICommand,
// CChangeTagEffect), and their ministers draw a countdown, on the host only.

namespace cp::features {

namespace {

constexpr uint32_t kDailyRollCallRva = 0x45CFBF;

uintptr_t g_rng_next = 0;
uintptr_t g_mt_state = 0;
uint32_t* g_rng_calls = nullptr;

// Stands in for Rng_Next: same registers in and out. The world state in EAX is replaced by the global one.
__declspec(naked) void shared_draw_thunk() {
    __asm {
        mov eax, [g_rng_calls]
        inc dword ptr [eax]
        mov eax, [g_mt_state]
        jmp dword ptr [g_rng_next]
    }
}

}  // namespace

void install_world_rng(const Config& config) {
    if (!config.sync_world_rng) {
        logf("sync_world_rng: disabled");
        return;
    }
    g_rng_next = hooks::exe_addr(game::kRngNextRva);
    g_mt_state = hooks::exe_addr(game::kMtStateRva);
    g_rng_calls = &game::rng_calls();
    if (!hooks::redirect_call(hooks::exe_addr(kDailyRollCallRva), g_rng_next,
                              reinterpret_cast<uintptr_t>(&shared_draw_thunk))) {
        log_off("sync_world_rng: site %08X not recognised, off", hooks::listing_va(kDailyRollCallRva));
        return;
    }
    logf("sync_world_rng: active, the AI's daily roll draws from the shared generator");
}

}  // namespace cp::features
