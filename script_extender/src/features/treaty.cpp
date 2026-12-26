#include "features/treaty.h"

#include <windows.h>

#include "tgl/support/submods.h"

#include "features/treaty/internal.h"
#include "features/treaty_ui.h"
#include "log.h"

// Treaties: docs/re/systems/treaties.md (plan), diplomacy.md (diplomatic actions, peace offers).
//
// - Keywords: right before CBManager_Load, `is_treaty_cb`, `treaty_action` (the action's type id) and
//   `se_treaty_money` (its money field in saves and commands) become dynamic lexer tokens.
//   CCasusBelliType's OnKeyword (vtable slot 4) gets a wrapper that marks a CB for `is_treaty_cb = yes`.
//   Both hooks chain to whatever is installed before them (demand_province uses the same two sites).
// - CTreatyAction: a CPeaceAction object (0x98 bytes: base action, CPeaceOffer at +0x28) plus an i64 at
//   +0x98, with a vtable copied from CPeaceAction's in which every slot that reads the war is replaced.
//   The terms are CWarGoals in the offer's war_goal vector (all selected), each with its own actor (who
//   gains) and receiver (who gives). DiplomaticAction_CreateByType gets an entry hook that builds one
//   for the `treaty_action` token: that covers multiplayer commands, saves and the diplomacy view.
// - The recipient: a human gets the vanilla DefaultDialog box (base slot 13) with our title and text; the
//   host's AI answers in AI_ProcessPendingProposals, where a hook on the type switch gives our chance.
// - Acceptance (slot 32, on every machine): every term is checked again and run with WarGoal_Execute,
//   the money moves, and both countries are repaired as after a peace.
//
// The code is in features/treaty/, one file per part; this one installs it.

namespace se::features {

using namespace treaty_impl;

void install_treaty(const Config& config) {
    if (!config.treaty) {
        logf("treaty: disabled");
        return;
    }
    if (!tgl::treaty_requested(host().game_dir, GetCommandLineW())) {
        logf("treaty: off, no ticked mod asks for it (the Treaty System submod, script_extender = \"treaty\" in a "
             ".mod, or a mod's common/se_partitions.txt)");
        return;
    }
    g_config = config;
    build_vtable();
    g_ai_back = hooks::exe_va(kAiTypeSwitch) + sizeof(kAiTypeSwitchBytes);
    g_ai_done = hooks::exe_va(kAiChanceDone);

    // The action side first: inert until the token exists.
    uintptr_t create = hooks::exe_va(kCreateByType);
    if (!hooks::expect_bytes(create, kCreateByTypeEntry, sizeof(kCreateByTypeEntry)) ||
        !(g_create_trampoline = hooks::make_trampoline(create, sizeof(kCreateByTypeEntry))) ||
        !hooks::jump_hook(create, kCreateByTypeEntry, sizeof(kCreateByTypeEntry),
                          reinterpret_cast<uintptr_t>(&create_by_type))) {
        log_off("treaty: DiplomaticAction_CreateByType at %08X is not the expected one; off", kCreateByType);
        return;
    }
    if (!hooks::jump_hook(hooks::exe_va(kAiTypeSwitch), kAiTypeSwitchBytes, sizeof(kAiTypeSwitchBytes),
                          reinterpret_cast<uintptr_t>(&ai_thunk))) {
        logf("treaty: the AI's proposal switch at %08X is not the expected one; the AI declines treaties",
             kAiTypeSwitch);
    }
    if (!treaty_ui::install(config)) {
        log_off("treaty: the screens could not be installed; off");
        return;
    }
    // Both sites are chained: demand_province (installed first) may hold them already, and is then
    // called through. The slot is chained the same way as the call: whatever is there is kept and logged
    // when it is not the vanilla method.
    uintptr_t slot = hooks::exe_va(game::kCbOnKeywordSlot);
    g_prev_on_keyword = read<uintptr_t>(slot);
    if (!g_prev_on_keyword ||
        !hooks::replace_pointer(slot, g_prev_on_keyword, reinterpret_cast<uintptr_t>(&on_keyword))) {
        log_off("treaty: CCasusBelliType's OnKeyword slot at %08X could not be replaced; off",
                game::kCbOnKeywordSlot);
        return;
    }
    if (g_prev_on_keyword != hooks::exe_va(game::kCbOnKeyword)) {
        logf("treaty: the OnKeyword slot at %08X was already replaced; chaining to it",
             game::kCbOnKeywordSlot);
    }
    if (!hooks::chain_call_logged("treaty", game::kCbManagerLoadCall, game::kCbManagerLoad,
                                  reinterpret_cast<uintptr_t>(&load_cbs), g_prev_load)) {
        return;
    }
    install_dismantle();
    logf("treaty: on (is_treaty_cb in cb_types.txt)");
}

}  // namespace se::features
