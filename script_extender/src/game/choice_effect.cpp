#include "game/choice_effect.h"

#include <cstring>
#include <set>

#include "game/game_loaded.h"
#include "game/localisation.h"
#include "game/script.h"
#include "hooks/memory.h"
#include "log.h"

namespace se::game {

namespace {

constexpr const char* kDefault = "default";
constexpr size_t kMaxEffects = 4;

ChoiceEffect* g_effects[kMaxEffects];
size_t g_count = 0;
uintptr_t g_prev_load = 0;

// The one whose vtable the effect object has.
const ChoiceEffect& effect_of(uintptr_t object) {
    uintptr_t vtable = read<uintptr_t>(object);
    size_t i = 0;
    while (i + 1 < g_count && vtable != reinterpret_cast<uintptr_t>(&g_effects[i]->vtable[1])) {
        ++i;
    }
    return *g_effects[i];
}

bool is_default(const std::string& value) {
    return _stricmp(value.c_str(), kDefault) == 0;
}

// Slot 11, Execute: thiscall (scope, ?), RET 8.
void __fastcall execute(uintptr_t object, void*, uintptr_t scope, int arg) {
    const ChoiceEffect& effect = effect_of(object);
    std::string value = GameString::copy(object + kEffectName);
    std::string flag; // empty: back to the government's
    if (!is_default(value)) {
        std::string kept = effect.flag_value(value);
        if (kept.empty()) {
            report_once(effect, "\"" + value + "\" is not " + effect.expected + "; ignored");
            return;
        }
        flag = effect.flag_prefix + kept;
    }
    int index = read<int>(scope + kScopeCountryIndex);
    if (index <= 0) {
        return;
    }
    choose_flag(scope, arg, effect.flag_prefix, flag);
    effect.forget(index);
}

// Slot 9, the tooltip: thiscall (std::string* out, scope, std::string by value, int), RET 0x28. `out` is
// uninitialised (the result); the callee destroys the string it got by value.
uintptr_t __fastcall tooltip(uintptr_t object, void*, uintptr_t out, uintptr_t, GameString by_value, int) {
    const ChoiceEffect& effect = effect_of(object);
    std::string value = GameString::copy(object + kEffectName);
    std::string line = localised(is_default(value) ? effect.default_text : effect.text);
    if (!is_default(value)) {
        size_t at = line.find(effect.placeholder);
        if (at != std::string::npos) {
            line.replace(at, std::strlen(effect.placeholder), effect.title(value));
        }
    }
    construct_string(out, line);
    if (by_value.capacity > GameString::kInlineCapacity) {
        game_delete(const_cast<char*>(by_value.ptr));
    }
    return out;
}

bool build(uintptr_t block, uintptr_t parser, int token, uintptr_t& result) {
    for (size_t i = 0; i < g_count; ++i) {
        ChoiceEffect& effect = *g_effects[i];
        if (!effect.token || token != effect.token) {
            continue;
        }
        uintptr_t object =
            build_template(block, parser, kTokenSetCountryFlag, hooks::exe_va(kSetCountryFlagVtable), result);
        if (object) {
            *reinterpret_cast<uintptr_t*>(object) = reinterpret_cast<uintptr_t>(&effect.vtable[1]);
        } else {
            logf("%s: an effect could not be built", effect.keyword);
        }
        return true;
    }
    return false;
}

// Replaces the CALL CBManager_Load (stdcall (manager, block)): our keywords are registered before the
// files that use them are read.
void __stdcall load_cbs(uintptr_t manager, uintptr_t block) {
    for (size_t i = 0; i < g_count; ++i) {
        ChoiceEffect& effect = *g_effects[i];
        if (effect.token) {
            continue;
        }
        if (lexer_ready()) {
            effect.token = add_token(effect.keyword);
            logf("%s: effect 0x%X", effect.keyword, effect.token);
        } else {
            logf("%s: the lexer is not ready before cb_types.txt; no effect", effect.keyword);
        }
    }
    reinterpret_cast<void(__stdcall*)(uintptr_t, uintptr_t)>(g_prev_load)(manager, block);
}

void forget_all() {
    for (size_t i = 0; i < g_count; ++i) {
        g_effects[i]->forget(0);
    }
}

// The hooks every choice effect shares.
bool install_shared(const char* keyword) {
    if (!hooks::chain_call_logged(keyword, kCbManagerLoadCall, kCbManagerLoad,
                                  reinterpret_cast<uintptr_t>(&load_cbs), g_prev_load)) {
        g_prev_load = 0;
        return false;
    }
    if (!add_effect_builder(&build)) {
        log_off("%s: no effect factory hook, off", keyword);
        return false;
    }
    if (!on_game_loaded(keyword, &forget_all)) {
        logf("%s: loaded saves keep what was read before (until the country's flags change)", keyword);
    }
    return true;
}

} // namespace

bool install_choice_effect(ChoiceEffect& effect) {
    static const bool shared = install_shared(effect.keyword);
    if (!shared || g_count == kMaxEffects) {
        log_off("%s: the effect cannot be added, off", effect.keyword);
        return false;
    }
    copy_effect_vtable(hooks::exe_va(kSetCountryFlagVtable), effect.vtable,
                       reinterpret_cast<uintptr_t>(&tooltip), reinterpret_cast<uintptr_t>(&execute));
    g_effects[g_count++] = &effect;
    return true;
}

void report_once(const ChoiceEffect& effect, const std::string& what) {
    static std::mutex mutex;
    static std::set<std::string> reported;
    std::lock_guard<std::mutex> lock(mutex);
    std::string line = std::string(effect.keyword) + ": " + what;
    if (reported.insert(line).second) {
        logf("%s", line.c_str());
    }
}

} // namespace se::game
