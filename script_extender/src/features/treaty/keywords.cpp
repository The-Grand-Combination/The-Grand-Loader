#include "features/treaty/internal.h"

#include <algorithm>
#include <cstdlib>
#include <string>

#include "features/treaty_ai_dismantle.h"
#include "features/treaty_ui.h"
#include "game/effects.h"
#include "log.h"

// The script keywords of treaty CBs, and the CBManager_Load / OnKeyword hooks that read them.

namespace se::features::treaty_impl {

namespace {

// Every word the plugin adds to the lexer for treaties, registered in this order. A keyword of a CB block is
// a flag (`= yes` puts the CB in `list`) or a factor (`= 1.5` is kept in `percent` as 150); one without
// either is read elsewhere, through `token_out`.
struct Keyword {
    const char* name;
    CbList& (*list)();
    CbPercent& (*percent)();
    int* token_out;
    int token;
};
Keyword g_keywords[] = {
    {"is_treaty_cb", &g_cbs, nullptr, nullptr, 0},
    {"treaty_action", nullptr, nullptr, &g_action_token, 0},   // the action's type id
    {"se_treaty_money", nullptr, nullptr, &g_money_token, 0},  // fields of the action in saves and commands
    // The giver's chosen puppet becomes the gainer's
    {"po_transfer_puppet", &g_transfer_puppet_cbs, nullptr, nullptr, 0},
    {"se_treaty_budget", nullptr, nullptr, &g_budget_token, 0},
    // In a forced treaty: free and already chosen; costs its infamy there too; factor of its points
    {"dismantle_free", &g_free_cbs, nullptr, nullptr, 0},
    {"dismantle_infamy", &g_infamy_cbs, nullptr, nullptr, 0},
    {"dismantle_cost", nullptr, &g_cost_percent, nullptr, 0},
    // Factor of the points of its further terms with one country
    {"repeat_cost", nullptr, &g_repeat_percent, nullptr, 0},
    // May be in a forced treaty
    {"is_dismantling_cb", &g_dismantling_cbs, nullptr, nullptr, 0},
    // What the term takes goes to its third country
    {"goes_to_third", &g_to_third_cbs, nullptr, nullptr, 0},
    // Its countries and states are those of common/se_partitions.txt
    {"po_partition", &g_partition_cbs, nullptr, nullptr, 0},
    // Factor of its value to an AI dismantler
    {"ai_dismantle_weight", nullptr, &g_ai_weight_percent, nullptr, 0},
};
bool g_registered = false;

int add_token(const char* name) {
    std::string s = name;
    GameString game_name(s);
    return fn<int(__cdecl*)(const GameString*, bool)>(game::kTokenAddDynamic)(&game_name, true);
}

void __stdcall register_tokens() {
    if (g_registered) {
        return;
    }
    if (!read<uint8_t>(hooks::exe_va(game::kLexerReady))) {
        logf("treaty: the lexer is not ready before cb_types.txt; treaties stay off");
        return;
    }
    for (Keyword& k : g_keywords) {
        k.token = add_token(k.name);
        if (k.token_out) {
            *k.token_out = k.token;
        }
        logf("treaty: token %s 0x%X", k.name, k.token);
    }
    for (DismantleEffect& d : g_dismantle_effects) {
        d.token = add_token(d.keyword);
        logf("treaty: effect %s 0x%X", d.keyword, d.token);
    }
    g_registered = true;
}

using OnKeywordFn = void(__fastcall*)(uintptr_t cb, void*, uintptr_t parser, int token);

}  // namespace

// Replaces the CALL CBManager_Load(manager, block) (stdcall; it deletes the block): registers our words,
// then hands the next in the chain the block of cb_types.txt with the plugin's treaty CBs appended.
void __stdcall load_cbs(uintptr_t manager, uintptr_t block) {
    register_tokens();
    using LoadFn = void(__stdcall*)(uintptr_t, uintptr_t);
    uintptr_t merged = g_registered ? treaty_ui::merged_cb_block() : 0;
    if (!merged) {
        reinterpret_cast<LoadFn>(g_prev_load)(manager, block);
    } else {
        reinterpret_cast<LoadFn>(g_prev_load)(manager, merged);
        if (block) {
            using DeleteFn = void(__fastcall*)(uintptr_t, void*, int);
            read<DeleteFn>(read<uintptr_t>(block))(block, nullptr, 1);
        }
    }
    // The treaty CBs' names and terms now, before the game can look one up: a key it looks up while
    // missing is inserted with the key as its text, and that one would then stay.
    treaty_ui::ensure_message_texts();
}

void __fastcall on_keyword(uintptr_t cb, void*, uintptr_t parser, int token) {
    const Keyword* keyword = nullptr;
    for (const Keyword& k : g_keywords) {
        if (k.token && k.token == token && (k.list || k.percent)) {
            keyword = &k;
        }
    }
    if (!keyword) {
        reinterpret_cast<OnKeywordFn>(g_prev_on_keyword)(cb, nullptr, parser, token);
        return;
    }
    if (keyword->percent) {
        const char* value = reinterpret_cast<const char*>(parser + game::kParserValueText);
        int percent = std::max(0, static_cast<int>(std::strtod(value, nullptr) * 100 + 0.5));
        keyword->percent()[cb] = percent;
        logf("treaty: %s: %s = %d%%", GameString::copy(cb + game::kCbName).c_str(), keyword->name, percent);
        return;
    }
    CbList& list = keyword->list();
    if (read<int>(parser + game::kParserValueToken) == game::kTokenYes &&
        std::find(list.begin(), list.end(), cb) == list.end()) {
        list.push_back(cb);
        logf("treaty: %s: %s", GameString::copy(cb + game::kCbName).c_str(), keyword->name);
    }
}

}  // namespace se::features::treaty_impl
