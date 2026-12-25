#include "game/game_loaded.h"

#include <cstddef>
#include <cstdint>

#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The CALL EconomyManager_UpdateFull (0x0068BF00) at 0x0066321D in Game_FinalizeLoadAndEnterGameplay
// (docs/re/systems/loading.md), which runs once per load: the handlers, then the original.

namespace se::game {

namespace {

constexpr uint32_t kFinalizeEconomyCall = 0x0066321D;
constexpr uint32_t kEconomyUpdateFull = 0x0068BF00;
constexpr size_t kMaxHandlers = 8;

uintptr_t g_previous = 0;
GameLoadedFn g_handlers[kMaxHandlers];
size_t g_count = 0;

void __stdcall run_handlers() {
    for (size_t i = 0; i < g_count; ++i) {
        g_handlers[i]();
    }
}

__declspec(naked) void game_loaded_thunk() {
    __asm {
        SE_SAVE_ALL
        call run_handlers
        SE_RESTORE_ALL
        jmp g_previous
    }
}

} // namespace

bool on_game_loaded(const char* feature, GameLoadedFn handler) {
    if (g_count == kMaxHandlers) {
        log_off("%s: too many features wait for the end of loading", feature);
        return false;
    }
    if (!g_previous) {
        uintptr_t previous = 0;
        if (!hooks::chain_call_logged(feature, kFinalizeEconomyCall, kEconomyUpdateFull,
                                      reinterpret_cast<uintptr_t>(&game_loaded_thunk), previous)) {
            return false;
        }
        g_previous = previous;
    }
    g_handlers[g_count++] = handler;
    return true;
}

} // namespace se::game
