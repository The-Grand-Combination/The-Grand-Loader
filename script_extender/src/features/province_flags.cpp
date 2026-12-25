#include "features/province_flags.h"

#include <cstdint>

#include "game/objects.h"
#include "game/triggers.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// has_province_flag (token 0x43B), the trigger the engine never implemented:
//
// - set_province_flag / clr_province_flag (CSetProvinceFlagEffect_Execute 0x00882A90,
//   CClrProvinceFlagEffect_Execute 0x00882B00) set and clear a flag in the CFlags of the scope's province
//   (province+0x328; lookup = its vtable slot 2, thiscall (const char* name), the entry's u8 +0x1C = set).
//   The province save writes them under `flags` and the loader reads them back.
// - The trigger factory (TriggerBlock_AddChild 0x008B33E0, slot 4 of every trigger block: thiscall
//   (block, parser, token), RET 8) has a case for has_country_flag (0x40A) and has_global_flag (0x79D) but
//   none for 0x43B: the default case logs an unknown trigger and appends nothing, so the condition is
//   always true, inside NOT too (an empty NOT is true).
//
// The factory's builder (one hook for every new trigger: game/triggers.h) takes 0x43B: it builds a
// has_country_flag trigger (CHasCountryFlagTrigger, 0x38 bytes, flag name std::string at +0x1C, appended to
// the block's vector at +0x08/+0x0C and parsed by the factory as usual), then points it at a copy of that
// vtable whose Evaluate (slot 6) looks the name up in the province of the scope (CEventScope+0x10; false when
// there is none, as CTerrainTrigger does) and whose tooltip (slot 10) is the has_country_flag one with the
// key HAVE_PROVINCE_FLAG / HAVE_NOT_PROVINCE_FLAG (vanilla localisation; the exe never references them): its
// two std::string::assign calls of the key (0x008CCC8A, 0x008CCF37) go to key_thunk, which swaps the key
// while this thread is in our tooltip. Reads only; the result depends on game state alone, so it is the same
// on every machine.

namespace se::features {

namespace {

using game::read;

constexpr int kTokenHasProvinceFlag = 0x43B;
constexpr int kTokenHasCountryFlag = 0x40A;

constexpr uint32_t kHasCountryFlagVtable = 0x00E307E8; // CHasCountryFlagTrigger::vftable
constexpr uint32_t kHasCountryFlagTooltip = 0x008CCBF0;
constexpr uint32_t kTriggerFlagName = 0x1C; // std::string

constexpr uint32_t kKeyCalls[] = {0x008CCC8A, 0x008CCF37}; // HAVE_NOT_COUNTRY_FLAG, HAVE_COUNTRY_FLAG
constexpr uint32_t kKeyHaveNot = 0x00E2D93C;               // "HAVE_NOT_COUNTRY_FLAG"
constexpr uint32_t kKeyHave = 0x00E2D954;                  // "HAVE_COUNTRY_FLAG"
constexpr char kProvinceHaveNot[] = "HAVE_NOT_PROVINCE_FLAG";
constexpr char kProvinceHave[] = "HAVE_PROVINCE_FLAG";

constexpr uint32_t kFlagsFind = 2; // CFlags slot 2: thiscall (const char* name) -> entry or 0

uintptr_t g_base_vtable = 0;
uintptr_t g_vtable_storage[game::kTriggerSlots + 1]; // [0] = RTTI locator, then the slots
uintptr_t g_vtable = 0;                              // &g_vtable_storage[1]
uintptr_t g_original_tooltip = 0;
uintptr_t g_assign = 0;
thread_local bool t_in_tooltip = false;

const char* game_string_text(uintptr_t s) {
    return read<uint32_t>(s + 0x14) > 15 ? read<const char*>(s) : reinterpret_cast<const char*>(s);
}

// Slot 6: bool thiscall Evaluate(CEventScope*), RET 4.
bool __fastcall evaluate(uintptr_t trigger, void*, uintptr_t scope) {
    int id = read<int>(scope + game::kScopeProvince);
    if (id <= 0) {
        return false;
    }
    uintptr_t flags = game::province(static_cast<uint32_t>(id)) + game::kProvinceFlags;
    using FindFn = uintptr_t(__fastcall*)(uintptr_t, void*, const char*);
    auto find = reinterpret_cast<FindFn>(read<uintptr_t>(read<uintptr_t>(flags) + kFlagsFind * 4));
    uintptr_t entry = find(flags, nullptr, game_string_text(trigger + kTriggerFlagName));
    return entry && read<uint8_t>(entry + game::kFlagSet) != 0;
}

// Slot 10: thiscall (std::string* out, ?, bool negated, ?), RET 0x10; returns out.
uintptr_t __fastcall tooltip(uintptr_t trigger, void*, uintptr_t out, uint32_t a, uint32_t negated,
                             uint32_t b) {
    using TooltipFn = uintptr_t(__fastcall*)(uintptr_t, void*, uintptr_t, uint32_t, uint32_t, uint32_t);
    t_in_tooltip = true;
    uintptr_t result = reinterpret_cast<TooltipFn>(g_original_tooltip)(trigger, nullptr, out, a, negated, b);
    t_in_tooltip = false;
    return result;
}

// args = the two stack arguments of std::string::assign: (const char* text, size_t size).
void __stdcall swap_key(uintptr_t* args) {
    if (!t_in_tooltip) {
        return;
    }
    if (args[0] == hooks::exe_va(kKeyHaveNot)) {
        args[0] = reinterpret_cast<uintptr_t>(kProvinceHaveNot);
        args[1] = sizeof(kProvinceHaveNot) - 1;
    } else if (args[0] == hooks::exe_va(kKeyHave)) {
        args[0] = reinterpret_cast<uintptr_t>(kProvinceHave);
        args[1] = sizeof(kProvinceHave) - 1;
    }
}

// Replaces the CALL std::string::assign of the tooltip's key: ECX = string, [esp + 4] = text, size.
__declspec(naked) void key_thunk() {
    __asm {
        SE_SAVE_ALL
        lea eax, [esp + SE_SAVED_ALL_BYTES + 4]
        push eax
        call swap_key
        SE_RESTORE_ALL
        jmp g_assign
    }
}

// The trigger factory's builder (game/triggers.h).
bool build(uintptr_t block, uintptr_t parser, int token, uintptr_t& result) {
    if (token != kTokenHasProvinceFlag) {
        return false;
    }
    uintptr_t trigger =
        game::build_trigger_template(block, parser, kTokenHasCountryFlag, g_base_vtable, result);
    if (trigger) {
        *reinterpret_cast<uintptr_t*>(trigger) = g_vtable;
    } else {
        logf("province_flags: a has_province_flag trigger could not be built");
    }
    return true;
}

} // namespace

void install_province_flags(const Config& config) {
    if (!config.province_flags) {
        logf("province_flags: disabled");
        return;
    }
    g_base_vtable = hooks::exe_va(kHasCountryFlagVtable);
    g_original_tooltip = hooks::exe_va(kHasCountryFlagTooltip);
    if (read<uintptr_t>(g_base_vtable + game::kTriggerSlotTooltip * 4) != g_original_tooltip) {
        log_off("province_flags: CHasCountryFlagTrigger vtable %08X not recognised, off",
                kHasCountryFlagVtable);
        return;
    }
    g_vtable =
        game::copy_trigger_vtable(g_base_vtable, g_vtable_storage, reinterpret_cast<uintptr_t>(&evaluate),
                                  reinterpret_cast<uintptr_t>(&tooltip));
    g_assign = hooks::exe_va(game::kStringAssign);
    bool keys = true;
    for (uint32_t site : kKeyCalls) {
        keys = keys && hooks::call_target(hooks::exe_va(site)) == g_assign;
    }
    if (!game::add_trigger_builder(&build)) {
        log_off("province_flags: no trigger factory hook, off");
        return;
    }
    if (keys) {
        for (uint32_t site : kKeyCalls) {
            hooks::redirect_call(hooks::exe_va(site), g_assign, reinterpret_cast<uintptr_t>(&key_thunk));
        }
    }
    logf("province_flags: active, has_province_flag works%s",
         keys ? "" : "; tooltip sites not recognised, it reads as has_country_flag");
}

} // namespace se::features
