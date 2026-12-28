#include "features/loaded_flag.h"

#include <cstdint>
#include <cstring>

#include "game/country_choice.h"
#include "game/effects.h"
#include "game/game_loaded.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The global flag `script_extender_loaded`: a mod's event with `NOT = { has_global_flag =
// script_extender_loaded }` tells the player that the plugin is not running.
//
// - Set: at the end of every load, a new game included (game/game_loaded.h), by set_global_flag's own
//   Execute (CSetGlobalFlagEffect_Execute 0x00882B60, thiscall (scope, ?), RET 8), on an object with only
//   the flag's name filled in: all it reads besides g_world. It sets the entry in the CFlags at world+0x64,
//   or adds one.
// - Never saved: a save that kept it would hide the warning from whoever loads that save without the
//   plugin. CFlags_WriteSet (0x0043C490) writes each set flag with the CALL at 0x0043C4C4: ESI = the
//   writer, stack = (const std::string* name, the token `yes`), callee cleans (RET 8). The thunk returns
//   without writing when the name is ours. The same function writes the country and province flags; the name
//   is reserved there too.
//
// Multiplayer: every machine with the plugin sets it at the same point, before the first day.

namespace se::features {

namespace {

constexpr char kFlagName[] = "script_extender_loaded";

constexpr uint32_t kSetGlobalFlagVtable = 0x00E2AD68;   // CSetGlobalFlagEffect::vftable
constexpr uint32_t kSetGlobalFlagExecute = 0x00882B60;  // its slot 11
constexpr uint32_t kEffectBytes = 0x3C;

constexpr uint32_t kWriteFlagCall = 0x0043C4C4;
constexpr uint32_t kWriteFlag = 0x0099FD80;

uintptr_t g_write_flag = 0;

void set_flag() {
    alignas(4) uint8_t effect[kEffectBytes] = {};
    std::string name = kFlagName;
    game::GameString game_name(name);
    std::memcpy(effect + game::kEffectName, &game_name, sizeof(game_name));
    using ExecuteFn = void(__fastcall*)(uintptr_t, void*, uintptr_t, int);
    auto execute =
        game::read<ExecuteFn>(hooks::exe_va(kSetGlobalFlagVtable) + game::kEffectSlotExecute * 4);
    execute(reinterpret_cast<uintptr_t>(effect), nullptr, 0, 0);
    logf("loaded_flag: %s set in this game", kFlagName);
}

// No allocation: it runs for every flag of a save.
int __stdcall is_ours(uintptr_t name) {
    constexpr uint32_t kLength = sizeof(kFlagName) - 1;
    if (game::read<uint32_t>(name + 0x10) != kLength) {
        return 0;
    }
    // Longer than the 15 characters a game string keeps inline.
    return std::memcmp(game::read<const char*>(name), kFlagName, kLength) == 0;
}

__declspec(naked) void write_flag_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [esp + SE_SAVED_ALL_BYTES + 4]
        call is_ours
        test eax, eax
        jnz ours
        SE_RESTORE_ALL
        jmp g_write_flag
    ours:
        SE_RESTORE_ALL
        ret 8
    }
}

}  // namespace

void install_loaded_flag() {
    if (game::read<uintptr_t>(hooks::exe_va(kSetGlobalFlagVtable) + game::kEffectSlotExecute * 4) !=
        hooks::exe_va(kSetGlobalFlagExecute)) {
        log_off("loaded_flag: CSetGlobalFlagEffect vtable %08X not recognised, off", kSetGlobalFlagVtable);
        return;
    }
    if (!game::on_game_loaded("loaded_flag", &set_flag)) {
        log_off("loaded_flag: not set in every game; a mod's warning may show although the plugin runs");
    }
    bool unsaved = hooks::chain_call_logged("loaded_flag", kWriteFlagCall, kWriteFlag,
                                            reinterpret_cast<uintptr_t>(&write_flag_thunk), g_write_flag);
    logf("loaded_flag: active, global flag %s%s", kFlagName, unsaved ? "" : "; saves keep it");
}

}  // namespace se::features
