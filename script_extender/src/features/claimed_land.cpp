#include "features/claimed_land.h"

#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "game/gui.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "game/plugin_interface.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Colonial levels: docs/re/systems/colonisation.md ("Colonial levels", "Claimed land").
//
// The game keeps the level in CProvince+0x190 and CState+0x84: 0 state, 1 protectorate, 2 colony. It reads
// and writes any number, and nearly all its code asks only whether it is above 0, so 3 is a colonial state
// like the others. Only history files give it: colonising a region still makes a protectorate. These places
// compare the number:
//
// - State_AddProvince (0x004CEB67: ESI = province, EBX = state) gives province and state the higher number of
//   the two. Claimed land is the lowest level, so where it meets a protectorate or a colony, theirs is the
//   level of both.
// - The upgrade. The game's own command (CCreateColonyCommand) takes a protectorate to a colony; at level 3
//   it now makes a protectorate, for what a new one costs (COLONIZATION_CREATE_PROTECTORATE_COST). Its
//   execute (0x005854E5), its check (0x0058591E), the button's click (0x007488BC) and the population view
//   (0x007BF400) load the level and compare it with 1: they get 1 for 3. Execute then writes the new level
//   from EDX (0x00585555: EAX = state). State_CanBecomeColony is replaced in the province view only
//   (0x0073F652, 0x00745D40), not for the country alert, whose text names a colony. The AI has its own test
//   and leaves claimed land as it is.
// - Pop_MaxRegiments (0x009658C7: ECX = province): the pop size a protectorate needs, not that of a non-core
//   province.
// - The province view: the frame of colony_button (0x0073F4A2: ECX = level, [ESP+0x48] = button, EDX = its
//   SetFrame) and the tooltips, whose keys are loaded into EDX (0x00745C37, 0x00745D95, 0x00745DD2;
//   population view 0x007BF459, 0x007BF47F) or pushed after their length of 15 (0x007BF28E, so our key has 15
//   characters too).
//
// Maintenance has no case for 3: claimed land costs none. Every site is checked before the first is written.
// The result depends on the game state alone, so it is the same on every machine.

namespace se::features {

namespace {

using game::kLevelClaimed;
using game::kLevelColony;
using game::kLevelProtectorate;
using game::kProvinceColonialLevel;
using game::kStateColonyStatus;
using game::read;

constexpr uint32_t kStateCanBecomeColony = 0x004D1ED0; // stdcall (state), AL; EDX is live in its callers
constexpr uint32_t kViewCanUpgradeCall = 0x0073F652;
constexpr uint32_t kTooltipCanUpgradeCall = 0x00745D40;

// Sites replaced by a JMP; where each one continues is the site plus its size.
struct Site {
    uint32_t va;
    uint32_t key; // the exe string whose address is the instruction's operand (relocated), or 0
    size_t size;
    unsigned char bytes[13];
};
constexpr Site kAddProvince = {0x004CEB67, 0, 8, {0x8B, 0x86, 0x90, 0x01, 0x00, 0x00, 0x85, 0xC0}};
constexpr Site kColonyCost = {0x004D5E90, 0, 6, {0x8B, 0x48, 0x4C, 0x2B, 0x48, 0x48}}; // EAX = state
constexpr Site kClickLevel = {0x007488BC, 0, 6, {0x8B, 0x87, 0x84, 0x00, 0x00, 0x00}};
constexpr Site kExecuteLevel = {0x005854E5, 0, 6, {0x8B, 0x80, 0x84, 0x00, 0x00, 0x00}};
constexpr Site kCheckLevel = {0x0058591E, 0, 6, {0x8B, 0x80, 0x84, 0x00, 0x00, 0x00}};
constexpr Site kPopViewLevel = {0x007BF400, 0, 6, {0x8B, 0x86, 0x84, 0x00, 0x00, 0x00}};
constexpr Site kRegimentLevel = {0x009658C7, 0, 6, {0x8B, 0x81, 0x90, 0x01, 0x00, 0x00}};
constexpr Site kNewLevel = {0x00585555, 0, 5, {0xBA, 0x02, 0x00, 0x00, 0x00}};
constexpr Site kButtonFrame = {
    0x0073F4A2, 0, 13, {0x33, 0xC0, 0x83, 0xF9, 0x01, 0x8B, 0x4C, 0x24, 0x48, 0x0F, 0x95, 0xC0, 0x40}};

constexpr uint32_t kKeyProtectorate = 0x00E1316C; // "PW_PROTECTORATE"
constexpr uint32_t kKeyUpgrade = 0x00E1317C;      // "PW_UPGRADE_TO_COLONY"
constexpr uint32_t kKeyCannot = 0x00E13194;       // "PW_CANT_UPGRADE_TO_COLONY"
constexpr Site kViewName = {0x00745C37, kKeyProtectorate, 5, {0xBA}};
constexpr Site kViewUpgrade = {0x00745D95, kKeyUpgrade, 5, {0xBA}};
constexpr Site kViewCannot = {0x00745DD2, kKeyCannot, 5, {0xBA}};
constexpr Site kPopViewName = {0x007BF28E, kKeyProtectorate, 5, {0x68}};
constexpr Site kPopViewUpgrade = {0x007BF459, kKeyUpgrade, 5, {0xBA}};
constexpr Site kPopViewCannot = {0x007BF47F, kKeyCannot, 5, {0xBA}};

constexpr uint32_t kEconomyDefines = 0x012586DC; // g_economyDefines
constexpr uint32_t kCountryDefines = 0x40;
constexpr uint32_t kProtectorateCost = 0x13C; // x1000

// Our strip has a frame per level, lowest first; the game's icon has the last two.
const char* const kSprite = "GFX_se_colony_icon";

const char kClaimedKey[] = "SE_CLAIMED_LAND";
const char kUpgradeKey[] = "SE_UPGRADE_TO_PROTECTORATE";
const char kCannotKey[] = "SE_CANT_UPGRADE_TO_PROTECTORATE";
static_assert(sizeof(kClaimedKey) - 1 == 15, "the population view passes the length of PW_PROTECTORATE");

uintptr_t g_add_province = 0; // trampolines: the replaced instructions, then the rest
uintptr_t g_colony_cost = 0;
uintptr_t g_can_become_colony = 0;
uintptr_t g_click_back = 0;
uintptr_t g_execute_back = 0;
uintptr_t g_check_back = 0;
uintptr_t g_pop_view_back = 0;
uintptr_t g_regiment_back = 0;
uintptr_t g_new_level_back = 0;
uintptr_t g_frame_back = 0;
uintptr_t g_view_name_back = 0;
uintptr_t g_view_upgrade_back = 0;
uintptr_t g_view_cannot_back = 0;
uintptr_t g_pop_name_back = 0;
uintptr_t g_pop_upgrade_back = 0;
uintptr_t g_pop_cannot_back = 0;
uintptr_t g_key_protectorate = 0; // the exe's keys, resolved
uintptr_t g_key_upgrade = 0;
uintptr_t g_key_cannot = 0;

// The button that has our strip, and the sprite it got (a later view may have a button at the same address).
uintptr_t g_button = 0;
uintptr_t g_sprite = 0;

// --- The level --------------------------------------------------------------------------------------

void set_level(uintptr_t province, int level) {
    *reinterpret_cast<int*>(province + kProvinceColonialLevel) = level;
}

// Before State_AddProvince levels the two.
void __stdcall join_levels(uintptr_t province, uintptr_t state) {
    int province_level = read<int>(province + kProvinceColonialLevel);
    int state_level = read<int>(state + kStateColonyStatus);
    if (province_level == kLevelClaimed &&
        (state_level == kLevelProtectorate || state_level == kLevelColony)) {
        set_level(province, state_level);
    } else if (state_level == kLevelClaimed &&
               (province_level == kLevelProtectorate || province_level == kLevelColony)) {
        *reinterpret_cast<int*>(state + kStateColonyStatus) = province_level;
        auto* id = read<const int*>(state + game::kStateProvinceIds);
        auto* end = read<const int*>(state + game::kStateProvinceIds + 4);
        for (; id != end; ++id) {
            set_level(game::province(static_cast<uint32_t>(*id)), province_level);
        }
    }
}

__declspec(naked) void add_province_thunk() {
    __asm {
        SE_SAVE_ALL
        push ebx
        push esi
        call join_levels
        SE_RESTORE_ALL
        jmp g_add_province
    }
}

// `mov eax, [object + level]` where the game then compares EAX with 1: 3 counts as 1.
#define SE_LEVEL_THUNK(name, object, offset, back)        \
    __declspec(naked) void name() {                       \
        __asm mov eax, dword ptr [object + offset]        \
        __asm cmp eax, 3                                  \
        __asm jne done                                    \
        __asm mov eax, 1                                  \
        __asm done:                                       \
        __asm jmp back                                    \
    }

static_assert(kLevelClaimed == 3 && kLevelProtectorate == 1 && kStateColonyStatus == 0x84 &&
                  kProvinceColonialLevel == 0x190,
              "the thunks have the numbers");
SE_LEVEL_THUNK(click_thunk, edi, 0x84, g_click_back)
SE_LEVEL_THUNK(execute_thunk, eax, 0x84, g_execute_back)
SE_LEVEL_THUNK(check_thunk, eax, 0x84, g_check_back)
SE_LEVEL_THUNK(pop_view_thunk, esi, 0x84, g_pop_view_back)
SE_LEVEL_THUNK(regiment_thunk, ecx, 0x190, g_regiment_back)

// The level CCreateColonyCommand gives (EDX): ECX is live.
__declspec(naked) void new_level_thunk() {
    __asm {
        mov edx, 2
        cmp dword ptr [eax + 0x84], 3
        jne done
        mov edx, 1
    done:
        jmp g_new_level_back
    }
}

// Replaces the CALLs of State_CanBecomeColony in the province view: true for claimed land too. EDX is live.
__declspec(naked) void can_upgrade_thunk() {
    __asm {
        mov eax, [esp + 4]
        cmp dword ptr [eax + 0x84], 3
        je yes
        jmp g_can_become_colony
    yes:
        mov al, 1
        ret 4
    }
}

int __cdecl protectorate_cost() {
    uintptr_t defines = read<uintptr_t>(read<uintptr_t>(hooks::exe_va(kEconomyDefines)) + kCountryDefines);
    return read<int>(defines + kProtectorateCost) / 1000;
}

// Entry of State_ColonyCost: EAX = state, the cost in EAX.
__declspec(naked) void colony_cost_thunk() {
    __asm {
        cmp dword ptr [eax + 0x84], 3
        je claimed
        jmp g_colony_cost
    claimed:
        jmp protectorate_cost
    }
}

// --- The province view and the population view -------------------------------------------------------

int __stdcall button_frame(int level, uintptr_t button) {
    bool ours = button && button == g_button && game::button_sprite(button) == g_sprite;
    if (!ours && button && level == kLevelClaimed) {
        if (uintptr_t sprite = game::new_sprite(kSprite)) {
            game::set_button_sprite(button, sprite);
            g_button = button;
            g_sprite = sprite;
            ours = true;
        } else {
            static bool logged = false;
            if (!logged) {
                logf("claimed_land: no sprite %s, claimed land has the protectorate's icon", kSprite);
                logged = true;
            }
        }
    }
    if (!ours) {
        return level == kLevelColony ? 2 : 1;
    }
    return level == kLevelClaimed ? 1 : level == kLevelProtectorate ? 2 : 3;
}

// EDX = the button's SetFrame, called next with ECX = button and EAX = frame.
__declspec(naked) void frame_thunk() {
    __asm {
        mov eax, [esp + 0x48]
        push edx
        push eax
        push ecx
        call button_frame
        pop edx
        mov ecx, [esp + 0x48]
        jmp g_frame_back
    }
}

// A mod that replaces "localisation" hides our CSV from the game.
void __cdecl add_texts() {
    static const std::vector<std::string> keys = {kClaimedKey, kUpgradeKey, kCannotKey};
    game::add_missing_texts(keys);
}

// `mov edx, key` of a tooltip: ours when the level at [object + level_at] is 3.
#define SE_KEY_THUNK(name, object, level_at, vanilla, ours, back) \
    __declspec(naked) void name() {                             \
        __asm cmp dword ptr [object + level_at], 3              \
        __asm je claimed                                        \
        __asm mov edx, vanilla                                  \
        __asm jmp back                                          \
        __asm claimed:                                          \
        SE_SAVE_ALL                                             \
        __asm call add_texts                                    \
        SE_RESTORE_ALL                                          \
        __asm mov edx, offset ours                              \
        __asm jmp back                                          \
    }

SE_KEY_THUNK(view_name_thunk, edx, 0x190, g_key_protectorate, kClaimedKey, g_view_name_back)
SE_KEY_THUNK(view_upgrade_thunk, edi, 0x84, g_key_upgrade, kUpgradeKey, g_view_upgrade_back)
SE_KEY_THUNK(view_cannot_thunk, edi, 0x84, g_key_cannot, kCannotKey, g_view_cannot_back)
SE_KEY_THUNK(pop_upgrade_thunk, esi, 0x84, g_key_upgrade, kUpgradeKey, g_pop_upgrade_back)
SE_KEY_THUNK(pop_cannot_thunk, esi, 0x84, g_key_cannot, kCannotKey, g_pop_cannot_back)

// `push key`, EDX = the state.
__declspec(naked) void pop_name_thunk() {
    __asm {
        cmp dword ptr [edx + 0x84], 3
        je claimed
        push g_key_protectorate
        jmp g_pop_name_back
    claimed:
        SE_SAVE_ALL
        call add_texts
        SE_RESTORE_ALL
        push offset kClaimedKey
        jmp g_pop_name_back
    }
}

// --- Install ----------------------------------------------------------------------------------------

struct Hook {
    const Site& site;
    void (*thunk)();
    uintptr_t* back;       // where the thunk continues
    bool trampoline;       // with the replaced instructions run first
};

const Hook kHooks[] = {
    {kAddProvince, &add_province_thunk, &g_add_province, true},
    {kColonyCost, &colony_cost_thunk, &g_colony_cost, true},
    {kClickLevel, &click_thunk, &g_click_back, false},
    {kExecuteLevel, &execute_thunk, &g_execute_back, false},
    {kCheckLevel, &check_thunk, &g_check_back, false},
    {kPopViewLevel, &pop_view_thunk, &g_pop_view_back, false},
    {kRegimentLevel, &regiment_thunk, &g_regiment_back, false},
    {kNewLevel, &new_level_thunk, &g_new_level_back, false},
    {kButtonFrame, &frame_thunk, &g_frame_back, false},
    {kViewName, &view_name_thunk, &g_view_name_back, false},
    {kViewUpgrade, &view_upgrade_thunk, &g_view_upgrade_back, false},
    {kViewCannot, &view_cannot_thunk, &g_view_cannot_back, false},
    {kPopViewName, &pop_name_thunk, &g_pop_name_back, false},
    {kPopViewUpgrade, &pop_upgrade_thunk, &g_pop_upgrade_back, false},
    {kPopViewCannot, &pop_cannot_thunk, &g_pop_cannot_back, false},
};
constexpr uint32_t kCanUpgradeCalls[] = {kViewCanUpgradeCall, kTooltipCanUpgradeCall};

// The bytes at the site now, its operand relocated.
void site_bytes(const Site& site, unsigned char* out) {
    memcpy(out, site.bytes, sizeof(site.bytes));
    if (site.key) {
        uint32_t address = static_cast<uint32_t>(hooks::exe_va(site.key));
        memcpy(out + 1, &address, sizeof(address));
    }
}

} // namespace

void install_claimed_land(const Config& config) {
    if (!config.claimed_land) {
        logf("claimed_land: disabled");
        return;
    }
    unsigned char bytes[sizeof(Site::bytes)];
    for (const Hook& hook : kHooks) {
        site_bytes(hook.site, bytes);
        if (!hooks::expect_bytes(hooks::exe_va(hook.site.va), bytes, hook.site.size)) {
            log_off("claimed_land: site %08X not recognised, off", hook.site.va);
            return;
        }
    }
    g_can_become_colony = hooks::exe_va(kStateCanBecomeColony);
    for (uint32_t site : kCanUpgradeCalls) {
        if (hooks::call_target(hooks::exe_va(site)) != g_can_become_colony) {
            log_off("claimed_land: site %08X not recognised, off", site);
            return;
        }
    }
    for (const Hook& hook : kHooks) {
        uintptr_t at = hooks::exe_va(hook.site.va);
        *hook.back = hook.trampoline ? hooks::make_trampoline(at, hook.site.size) : at + hook.site.size;
        if (!*hook.back) {
            log_off("claimed_land: no memory for a trampoline, off");
            return;
        }
    }
    g_key_protectorate = hooks::exe_va(kKeyProtectorate);
    g_key_upgrade = hooks::exe_va(kKeyUpgrade);
    g_key_cannot = hooks::exe_va(kKeyCannot);

    bool done = true;
    for (const Hook& hook : kHooks) {
        site_bytes(hook.site, bytes);
        done = hooks::jump_hook(hooks::exe_va(hook.site.va), bytes, hook.site.size,
                                reinterpret_cast<uintptr_t>(hook.thunk)) && done;
    }
    for (uint32_t site : kCanUpgradeCalls) {
        done = hooks::redirect_call(hooks::exe_va(site), g_can_become_colony,
                                    reinterpret_cast<uintptr_t>(&can_upgrade_thunk)) && done;
    }
    bool icon = game::load_plugin_gfx();
    logf("claimed_land: active, colonial = %d is a level below the protectorate%s%s", kLevelClaimed,
         icon ? "" : "; without its icon", done ? "" : "; some sites could not be written");
}

} // namespace se::features
