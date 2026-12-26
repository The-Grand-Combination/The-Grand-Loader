#include "features/direct_immigration.h"

#include <windows.h>

#include <cstdint>

#include "features/immigration/arrows.h"
#include "features/immigration/choices.h"
#include "features/immigration/cost.h"
#include "features/immigration/gui_file.h"
#include "features/immigration/simulation.h"
#include "features/immigration/window.h"
#include "game/game_loaded.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Direct Immigration, put together: immigration/choices (flags and orders), simulation (chances and scores),
// cost (administration), window, arrows. docs/re/systems/migration.md.
//
// Entering a game: the choices are read from the countries' flags at the entry of
// Game_FinalizeLoadAndEnterGameplay (0x00662010 `55 8B EC 83 E4 C0`: PUSH EBP; MOV EBP,ESP; AND ESP,-0x40;
// no arguments in registers, no worker running), before the load computes anything with them, and again near
// its end (game/game_loaded.h).

namespace se::features {

namespace {

constexpr uint32_t kFinalize = 0x00662010;
constexpr unsigned char kFinalizeBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xC0};

uintptr_t g_finalize = 0;
// Every site of the simulation is hooked. Without it no choice is ever read, so the hooks that were
// installed change nothing.
bool g_active = false;

void entering_game() {
    if (!g_active) {
        return;
    }
    immigration::forget_transfers();
    immigration::forget_costs();
    immigration::read_all_choices();
}

__declspec(naked) void finalize_thunk() {
    __asm {
        SE_SAVE_ALL
        call entering_game
        SE_RESTORE_ALL
        jmp g_finalize
    }
}

bool loading_recognised() {
    uintptr_t finalize = hooks::exe_va(kFinalize);
    if (!hooks::expect_bytes(finalize, kFinalizeBytes, sizeof(kFinalizeBytes)) ||
        !(g_finalize = hooks::make_trampoline(finalize, sizeof(kFinalizeBytes)))) {
        log_off("direct_immigration: site %08X not recognised or could not be copied, off", kFinalize);
        return false;
    }
    return true;
}

bool hook_loading() {
    bool ok = hooks::jump_hook(hooks::exe_va(kFinalize), kFinalizeBytes, sizeof(kFinalizeBytes),
                               reinterpret_cast<uintptr_t>(&finalize_thunk));
    return game::on_game_loaded("direct_immigration", &entering_game) && ok;
}

} // namespace

void install_direct_immigration(const Config& config) {
    if (!config.direct_immigration) {
        logf("direct_immigration: disabled");
        return;
    }
    if (!immigration::window_recognised() || !immigration::simulation_recognised() ||
        !immigration::cost_recognised() || !immigration::order_recognised() || !loading_recognised()) {
        return; // each logs what it did not recognise; nothing was changed
    }
    bool ok = hook_loading();
    ok = immigration::hook_simulation() && ok;
    ok = immigration::hook_cost(config.direct_immigration_admin) && ok;
    ok = ok && immigration::hook_order(config.direct_immigration_log);
    if (!ok) {
        log_off("direct_immigration: a site could not be written, off");
        return;
    }
    g_active = true;
    if (!immigration::hook_window(config.direct_immigration_log)) {
        return;
    }
    immigration::hook_gui_file(); // logs a failure; a mod with the window in its own .gui works without it
    // The arrows are only shown: without them the rest works.
    bool arrows = immigration::install_arrows();
    logf("direct_immigration: active, Direct Immigration window in the province view, %d%% more "
         "administration spending per choice%s%s",
         config.direct_immigration_admin, arrows ? ", arrows on the map" : "",
         config.direct_immigration_log ? ", logging clicks" : "");
}

} // namespace se::features
