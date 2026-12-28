#include "game/game_loaded.h"

#include <cstddef>
#include <cstdint>

#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Game_FinalizeLoadAndEnterGameplay (docs/re/systems/loading.md) runs once per load and splits on
// world+0xD10, which is 1 for a game read from a save. One CALL in each branch, so exactly one of them runs:
//   new game: 0x0066321D, EconomyManager_UpdateFull (0x0068BF00), no stack arguments;
//   save:     0x006636E4, FUN_00458200, one stack argument, left in place for it.
// At both: the handlers, then the original.

namespace se::game {

namespace {

constexpr uint32_t kNewGameCall = 0x0066321D;
constexpr uint32_t kEconomyUpdateFull = 0x0068BF00;
constexpr uint32_t kSavedGameCall = 0x006636E4;
constexpr uint32_t kSavedGameFunction = 0x00458200;
constexpr size_t kMaxHandlers = 8;

uintptr_t g_new_game_previous = 0;
uintptr_t g_saved_game_previous = 0;
GameLoadedFn g_handlers[kMaxHandlers];
size_t g_count = 0;

void __stdcall run_handlers() {
    for (size_t i = 0; i < g_count; ++i) {
        g_handlers[i]();
    }
}

__declspec(naked) void new_game_thunk() {
    __asm {
        SE_SAVE_ALL
        call run_handlers
        SE_RESTORE_ALL
        jmp g_new_game_previous
    }
}

__declspec(naked) void saved_game_thunk() {
    __asm {
        SE_SAVE_ALL
        call run_handlers
        SE_RESTORE_ALL
        jmp g_saved_game_previous
    }
}

// Each site is tried until it is hooked; the handlers run only for the kinds of load whose site is.
bool hook_site(const char* feature, uint32_t site, uint32_t original, void (*thunk)(), uintptr_t& previous) {
    return previous ||
           hooks::chain_call_logged(feature, site, original, reinterpret_cast<uintptr_t>(thunk), previous);
}

} // namespace

bool on_game_loaded(const char* feature, GameLoadedFn handler) {
    if (g_count == kMaxHandlers) {
        log_off("%s: too many features wait for the end of loading", feature);
        return false;
    }
    bool new_games = hook_site(feature, kNewGameCall, kEconomyUpdateFull, &new_game_thunk, g_new_game_previous);
    bool saves =
        hook_site(feature, kSavedGameCall, kSavedGameFunction, &saved_game_thunk, g_saved_game_previous);
    g_handlers[g_count++] = handler;
    return new_games && saves;
}

} // namespace se::game
