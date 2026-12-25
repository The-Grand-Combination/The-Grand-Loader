#include "features/immigration/cost.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <cstring>

#include "features/immigration/choices.h"
#include "features/immigration/rules.h"
#include "features/immigration/sites.h"
#include "game/gui.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Budget: docs/re/systems/economy.md ("Budget spending").
//
// - Country_PayBudget (0x0050B9B0) stores what each of the four spendings costs with its slider at 100%, then
//   charges it (slot 6 of CDistributionSetting: cost x slider leaves the treasury, and the share paid is what
//   the pops get). At 0x0050BDC4, MOV [EAX+0x30],EDX; MOV EDX,[EBP-0x3C]; MOV [EAX+0x34],EDX, EAX = setting,
//   EBX = country, ECX = its index + 1: administration's (1) gets `direct_immigration_admin` percent more
//   per choice in force. The budget view and its tooltips read the same field. The pops' pay does not
//   change: the extra is lost to the country.
// - The slider's tooltip gets a line for it after DistributionSetting_LimitText (0x00437850, thiscall (this,
//   texts*) RET 4, the first text a std::string at +0; its only CALL is 0x00607A3E, in the budget view).

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

constexpr const char* kCostKey = "DIRECT_IMMIGRATION_BUDGET";

constexpr uint32_t kStoreCost = 0x0050BDC4;
constexpr unsigned char kStoreCostBytes[] = {0x89, 0x50, 0x30, 0x8B, 0x55, 0xC4, 0x89, 0x50, 0x34};
constexpr uint32_t kAdministrationVtable = 0x00DF8014;
constexpr uint32_t kLimitText = 0x00437850;
constexpr uint32_t kLimitTextCall = 0x00607A3E;
constexpr uint32_t kSettingPaid = 0x08;    // i64, 0x8000 = all of the cost
constexpr uint32_t kSettingSlider = 0x10;  // i64, 0x8000 = 100%
constexpr uint32_t kSettingCountry = 0x20; // CCountry*
constexpr uint32_t kSettingCost = 0x30;    // i64 money a day with the slider at 100%, x1000
constexpr uint32_t kCountrySettings = 0x1234;
constexpr uint32_t kAdministration = 1 * 4;

int g_percent = 0;        // direct_immigration_admin
int64_t g_plain_cost = 0; // the player's administration without the choices, for the tooltips
uintptr_t g_store_cost_back = 0;
uintptr_t g_limit_text = 0;

void __stdcall store_administration_cost(uintptr_t setting, uint32_t low, uint32_t high, uintptr_t country) {
    int64_t cost = static_cast<int64_t>(static_cast<uint64_t>(high) << 32 | low);
    int index = read<int>(country + game::kCountryIndex);
    if (index == game::player_index()) {
        g_plain_cost = cost;
    }
    *reinterpret_cast<int64_t*>(setting + kSettingCost) = raised_cost(cost, used(index) * g_percent);
}

// The flags are free: the site is followed by a CMP.
__declspec(naked) void store_cost_thunk() {
    __asm {
        cmp ecx, 2
        je administration
        mov [eax + 0x30], edx
        mov edx, [ebp - 0x3C]
        mov [eax + 0x34], edx
        jmp g_store_cost_back
    administration:
        SE_SAVE_ALL
        push ebx
        push dword ptr [ebp - 0x3C]
        push edx
        push eax
        call store_administration_cost
        SE_RESTORE_ALL
        mov edx, [ebp - 0x3C]
        jmp g_store_cost_back
    }
}

// "12.3": what `choices` add a day to the player's administration, with its slider where it is.
std::string cost_money(int choices) {
    uintptr_t country = game::country(game::player_index());
    if (!country) {
        return "0.0";
    }
    uintptr_t setting = read<uintptr_t>(read<uintptr_t>(country + kCountrySettings) + kAdministration);
    int64_t plain = g_plain_cost;
    if (plain == 0) { // no day has passed since the load: the saved cost includes the choices
        plain = read<int64_t>(setting + kSettingCost) * 100 /
                (100 + used(read<int>(country + game::kCountryIndex)) * g_percent);
    }
    int64_t extra = raised_cost(plain, choices * g_percent) - plain;
    int64_t tenths = (extra * read<int64_t>(setting + kSettingSlider) >> 15) / 100 >> 15;
    return std::to_string(tenths / 10) + "." + std::to_string(tenths % 10);
}

// Replaces the CALL of DistributionSetting_LimitText: ours is one more line for the administration.
uintptr_t __fastcall limit_text(uintptr_t setting, uintptr_t, uintptr_t out) {
    using TextFn = uintptr_t(__fastcall*)(uintptr_t, uintptr_t, uintptr_t);
    uintptr_t result = reinterpret_cast<TextFn>(g_limit_text)(setting, 0, out);
    if (read<uintptr_t>(setting) != hooks::exe_va(kAdministrationVtable)) {
        return result;
    }
    int country = read<int>(read<uintptr_t>(setting + kSettingCountry) + game::kCountryIndex);
    int count = used(country);
    if (count == 0 || g_percent == 0 || country != game::player_index()) {
        return result;
    }
    static const std::string line = [] {
        auto texts = game::read_localisation({kCostKey});
        return texts.count(kCostKey)
                   ? texts[kCostKey]
                   : std::string("Direct Immigration: \xA7R+$MONEY$\xA4\xA7W per day (+$VALUE$%)");
    }();
    std::string text = GameString::copy(result);
    if (!text.empty() && text.back() != '\n') {
        text += '\n';
    }
    game::assign_string(result, text + with_cost(line, count));
    return result;
}

const JumpSite kSites[] = {{kStoreCost, kStoreCostBytes, store_cost_thunk, &g_store_cost_back}};

} // namespace

// How much of the choices' effect the country pays for, 0-kFullEffect: the share of the administration
// spending paid last (what the treasury could afford of the slider), or the slider when it costs nothing.
int effect_of(int country) {
    uintptr_t setting =
        read<uintptr_t>(read<uintptr_t>(game::country(country) + kCountrySettings) + kAdministration);
    int64_t share =
        read<int64_t>(setting + (read<int64_t>(setting + kSettingCost) > 0 ? kSettingPaid : kSettingSlider));
    return static_cast<int>(std::clamp<int64_t>(share, 0, 0x8000) * kFullEffect >> 15);
}

std::string with_cost(std::string text, int choices) {
    auto put = [&text](const char* name, const std::string& value) {
        if (size_t at = text.find(name); at != std::string::npos) {
            text.replace(at, std::strlen(name), value);
        }
    };
    put("$VALUE$", std::to_string(choices * g_percent));
    put("$MONEY$", cost_money(choices));
    int player = game::player_index();
    put("$EFFECT$", std::to_string(game::country(player) ? effect_of(player) * 100 / kFullEffect : 0));
    return text;
}

void forget_costs() {
    g_plain_cost = 0;
}

bool cost_recognised() {
    if (hooks::call_target(hooks::exe_va(kLimitTextCall)) != hooks::exe_va(kLimitText)) {
        log_off("direct_immigration: site %08X not recognised, off", kLimitTextCall);
        return false;
    }
    return recognised(kSites);
}

bool hook_cost(int percent_per_choice) {
    g_percent = percent_per_choice;
    g_limit_text = hooks::exe_va(kLimitText);
    bool ok = hook(kSites);
    return hooks::redirect_call(hooks::exe_va(kLimitTextCall), g_limit_text,
                                reinterpret_cast<uintptr_t>(&limit_text)) &&
           ok;
}

} // namespace se::features::immigration
