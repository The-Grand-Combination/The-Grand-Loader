#include "features/stability/brigade_size.h"

#include <cstdint>

#include "game/units.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The AI's army code takes every brigade for 3000 men, whatever max_strength its unit type has
// (docs/re/systems/ai-military.md). Each place where it does gets the real figure. With max_strength = 3
// all of them compute what they did.
//
// AI_AssignArmyTargets (0x0084DFC0) sends an army to a distant region: the only way to a naval invasion.
// EBX = army, XMM1 = its brigades * 0.75; an army with no more men than XMM1 * 3 is not sent to a hostile
// one:
//   0x0084E3BB  MULSD XMM1,[3.0]           XMM1 = 75 % of the men of its full brigades, in thousands
//
// The rest compares brigades with the supply limit of a province (men; attrition counts men too):
//   0x0082C9CB  IMUL EDI,EDI,3000          0x0082C7F0: army at [EBP-8]
//   0x0082CDD2, 0x0082D012  IMUL ECX,ECX,3000
//   0x0082CE0E, 0x0082D04E  LEA EDX,[EDI+EDI*2] / CVTSI2SS XMM0,EDX
//                                          AIArmy_FindEmbarkProvince (0x0082CAA0): army at [EBP+0xC]
//   0x0082B844, 0x0082BBBC  LEA ECX,[EAX+EAX*2] / MOV EAX,0x10624DD3
//                                          AIArmy_ScoreProvince (0x0082AEA0): CAIArmy at [EBP+8]; its army
//                                          argument is overwritten by then, so all the armies it commands
//   0x0084EAA7  EAX = [EBP+0x10] - ESI / 3               } AIKing_PickGarrisonProvinces (0x0084E9F0); the
//   0x0084EEFE  EAX = [EBP-0x24] - (ECX / 3) * 3         } first is in brigades, tripled right after it
//   0x0085201A  EAX = ECX / 3              AI_UnitTargetScan (0x00851BD0), from here on
//   0x008521E5  LEA EDI,[ESI+ESI*2] / MOV ESI,[EDX+EBX*4]
//   0x00852273  EDI = ECX / 3
//   0x00852800  LEA ECX,[ECX+ECX*2] / SUB ECX,EAX
//   0x00852809  EBX = ECX / 3
//   0x0085290F  LEA EAX,[ECX+ECX*2] / SUB EDI,EAX        EAX is overwritten by the next instruction
//   0x00852914  EAX = EDI / 3
//
// Divisions by 3 are a multiply by 0x55555556 and shifts over several instructions; the thunk jumps past
// them, where EDX and, but for its result, EAX are dead. The last two functions move the brigades of a whole
// country: their size is its average, worked out once at the start of each, in the calls 0x0084B51B and
// 0x0085149D. Everything is an integer from the game's state, the same on every machine. All sites are
// replaced or none: one half counting 3000 men and the other not would move brigades back and forth.

namespace cp::features {

namespace {

constexpr const char* kKey = "fix_ai_brigade_size";

int32_t g_country_brigade_men = kVanillaBrigadeMen; // of the country whose AI runs

struct Brigades {
    int64_t men = 0; // when full
    int32_t count = 0;

    void add_army(uintptr_t army) {
        for (uintptr_t node = game::read32(army + game::kUnitPlannedList); node;
             node = game::read32(node + game::kNodeNext)) {
            uintptr_t definition =
                game::read32(game::read32(node + game::kNodeObject) + game::kSubUnitDefinition);
            men += static_cast<int32_t>(game::read32(definition + game::kDefinitionMaxStrength));
            ++count;
        }
    }

    int32_t average() const {
        return count && men >= count ? static_cast<int32_t>(men / count) : kVanillaBrigadeMen;
    }
};

int32_t army_brigade_men(uintptr_t army) {
    Brigades brigades;
    brigades.add_army(army);
    return brigades.average();
}

// What the thunks call: (value of the site, the object it is about).

int32_t __cdecl men_of_army_brigades(int32_t brigades, uintptr_t army) {
    return brigades * army_brigade_men(army);
}

int32_t __cdecl thousands_of_army_brigades(int32_t brigades, uintptr_t army) {
    return thousands_of_men(brigades, army_brigade_men(army));
}

int32_t __cdecl thousands_of_ai_army_brigades(int32_t brigades, uintptr_t ai_army) {
    Brigades all;
    for (uintptr_t node = game::read32(ai_army + game::kAiArmyUnits); node;
         node = game::read32(node + game::kNodeNext)) {
        all.add_army(game::read32(node + game::kNodeObject));
    }
    return thousands_of_men(brigades, all.average());
}

int32_t __cdecl thousands_of_country_brigades(int32_t brigades, uintptr_t) {
    return thousands_of_men(brigades, g_country_brigade_men);
}

int32_t __cdecl country_brigades_within(int32_t thousands, uintptr_t) {
    return brigades_within(thousands, g_country_brigade_men);
}

// `share` = brigades * 0.75; replaced by 75 % of the men of the army's full brigades, in thousands.
void __cdecl needed_strength(double* share, uintptr_t army) {
    Brigades brigades;
    brigades.add_army(army);
    *share = static_cast<double>(brigades.men) * 0.75 / 1000.0;
}

void __cdecl measure_country(uintptr_t king) {
    Brigades brigades;
    uintptr_t country = game::country(game::read32(king + game::kAiCountryJobCountry));
    for (uintptr_t node = game::read32(country + game::kCountryUnits); node;
         node = game::read32(node + game::kNodeNext)) {
        uintptr_t unit = game::read32(node + game::kNodeObject);
        if (game::is_army(unit)) {
            brigades.add_army(unit);
        }
    }
    g_country_brigade_men = brigades.average();
}

// clang-format off

// Where CP_SAVE_ALL leaves each register, and the low half of XMM1
#define SAVED_EDI 132
#define SAVED_EBX 148
#define SAVED_EDX 152
#define SAVED_ECX 156
#define SAVED_XMM1 16

// EAX = function(value, object), with every register of the game still saved
#define CALL_WITH(function, value, object) \
    __asm push object                      \
    __asm push value                       \
    __asm call function                    \
    __asm add esp, 8

uintptr_t g_needed_strength_resume = 0;
__declspec(naked) void needed_strength_thunk() {
    CP_SAVE_ALL
    __asm {
        lea eax, [esp + SAVED_XMM1]
        push ebx
        push eax
        call needed_strength
        add esp, 8
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_needed_strength_resume]
}

// `saved` = function(value, object), then on with the game
#define VALUE_THUNK(name, resume, function, value, object, saved) \
    uintptr_t resume = 0;                                         \
    __declspec(naked) void name() {                               \
        CP_SAVE_ALL                                               \
        CALL_WITH(function, value, object)                        \
        __asm mov [esp + saved], eax                              \
        CP_RESTORE_ALL                                            \
        __asm jmp dword ptr [resume]                              \
    }
VALUE_THUNK(army_fits_thunk, g_army_fits_resume, men_of_army_brigades, edi, dword ptr [ebp - 8], SAVED_EDI)
VALUE_THUNK(embark_fits_thunk_a, g_embark_fits_resume_a,
            men_of_army_brigades, ecx, dword ptr [ebp + 0x0C], SAVED_ECX)
VALUE_THUNK(embark_fits_thunk_b, g_embark_fits_resume_b,
            men_of_army_brigades, ecx, dword ptr [ebp + 0x0C], SAVED_ECX)
VALUE_THUNK(near_room_thunk, g_near_room_resume, country_brigades_within, ecx, 0, CP_SAVED_EAX)
VALUE_THUNK(region_room_thunk, g_region_room_resume, country_brigades_within, ecx, 0, SAVED_EDI)
VALUE_THUNK(excess_thunk, g_excess_resume, country_brigades_within, ecx, 0, SAVED_EBX)
VALUE_THUNK(other_room_thunk, g_other_room_resume, country_brigades_within, edi, 0, CP_SAVED_EAX)

#define EMBARK_EXCESS_THUNK(name, resume)                                  \
    uintptr_t resume = 0;                                                  \
    __declspec(naked) void name() {                                        \
        CP_SAVE_ALL                                                        \
        CALL_WITH(thousands_of_army_brigades, edi, dword ptr [ebp + 0x0C]) \
        __asm mov [esp + SAVED_EDX], eax                                   \
        CP_RESTORE_ALL                                                     \
        __asm cvtsi2ss xmm0, edx                                           \
        __asm jmp dword ptr [resume]                                       \
    }
EMBARK_EXCESS_THUNK(embark_excess_thunk_a, g_embark_excess_resume_a)
EMBARK_EXCESS_THUNK(embark_excess_thunk_b, g_embark_excess_resume_b)

#define SCORE_THUNK(name, resume)                                          \
    uintptr_t resume = 0;                                                  \
    __declspec(naked) void name() {                                        \
        CP_SAVE_ALL                                                        \
        CALL_WITH(thousands_of_ai_army_brigades, eax, dword ptr [ebp + 8]) \
        __asm mov [esp + SAVED_ECX], eax                                   \
        CP_RESTORE_ALL                                                     \
        __asm mov eax, 0x10624DD3                                          \
        __asm jmp dword ptr [resume]                                       \
    }
SCORE_THUNK(score_thunk_a, g_score_resume_a)
SCORE_THUNK(score_thunk_b, g_score_resume_b)

uintptr_t g_garrison_need_resume = 0;
__declspec(naked) void garrison_need_thunk() {
    CP_SAVE_ALL
    CALL_WITH(country_brigades_within, esi, 0)
    __asm mov [esp + CP_SAVED_EAX], eax
    CP_RESTORE_ALL
    __asm {
        neg eax
        add eax, [ebp + 0x10]
        jmp dword ptr [g_garrison_need_resume]
    }
}

uintptr_t g_garrison_left_resume = 0;
__declspec(naked) void garrison_left_thunk() {
    CP_SAVE_ALL
    CALL_WITH(country_brigades_within, ecx, 0)
    __asm mov [esp + CP_SAVED_EAX], eax
    CP_RESTORE_ALL
    __asm {
        lea eax, [eax + eax * 2]
        neg eax
        add eax, [ebp - 0x24]
        jmp dword ptr [g_garrison_left_resume]
    }
}

uintptr_t g_region_men_resume = 0;
__declspec(naked) void region_men_thunk() {
    CP_SAVE_ALL
    CALL_WITH(thousands_of_country_brigades, esi, 0)
    __asm mov [esp + SAVED_EDI], eax
    CP_RESTORE_ALL
    __asm {
        mov esi, [edx + ebx * 4]
        jmp dword ptr [g_region_men_resume]
    }
}

uintptr_t g_excess_men_resume = 0;
__declspec(naked) void excess_men_thunk() {
    CP_SAVE_ALL
    CALL_WITH(thousands_of_country_brigades, ecx, 0)
    __asm {
        sub eax, [esp + CP_SAVED_EAX]
        mov [esp + SAVED_ECX], eax
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_excess_men_resume]
}

uintptr_t g_other_men_resume = 0;
__declspec(naked) void other_men_thunk() {
    CP_SAVE_ALL
    CALL_WITH(thousands_of_country_brigades, ecx, 0)
    __asm sub [esp + SAVED_EDI], eax
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_other_men_resume]
}

// The two calls: the CAIKing is the first stack argument of both.
#define MEASURE_THUNK(name, original)                       \
    uintptr_t original = 0;                                 \
    __declspec(naked) void name() {                         \
        CP_SAVE_ALL                                         \
        __asm push dword ptr [esp + CP_SAVED_ALL_BYTES + 4] \
        __asm call measure_country                          \
        __asm add esp, 4                                    \
        CP_RESTORE_ALL                                      \
        __asm jmp dword ptr [original]                      \
    }
MEASURE_THUNK(unit_scan_thunk, g_unit_scan)
MEASURE_THUNK(garrisons_thunk, g_garrisons)

struct Site {
    uint32_t rva;
    uint32_t resume_rva;
    unsigned char size;  // bytes replaced
    unsigned char bytes[8];
    void (*thunk)();
    uintptr_t* resume;
};

const Site kSites[] = {
    {0x44E3BB, 0x44E3C3, 8, {0xF2, 0x0F, 0x59, 0x0D}, &needed_strength_thunk, &g_needed_strength_resume},
    {0x42C9CB, 0x42C9D1, 6, {0x69, 0xFF, 0xB8, 0x0B, 0, 0}, &army_fits_thunk, &g_army_fits_resume},
    {0x42CDD2, 0x42CDD8, 6, {0x69, 0xC9, 0xB8, 0x0B, 0, 0}, &embark_fits_thunk_a, &g_embark_fits_resume_a},
    {0x42D012, 0x42D018, 6, {0x69, 0xC9, 0xB8, 0x0B, 0, 0}, &embark_fits_thunk_b, &g_embark_fits_resume_b},
    {0x42CE0E, 0x42CE15, 7, {0x8D, 0x14, 0x7F, 0xF3, 0x0F, 0x2A, 0xC2},
     &embark_excess_thunk_a, &g_embark_excess_resume_a},
    {0x42D04E, 0x42D055, 7, {0x8D, 0x14, 0x7F, 0xF3, 0x0F, 0x2A, 0xC2},
     &embark_excess_thunk_b, &g_embark_excess_resume_b},
    {0x42B844, 0x42B84C, 8, {0x8D, 0x0C, 0x40, 0xB8, 0xD3, 0x4D, 0x62, 0x10},
     &score_thunk_a, &g_score_resume_a},
    {0x42BBBC, 0x42BBC4, 8, {0x8D, 0x0C, 0x40, 0xB8, 0xD3, 0x4D, 0x62, 0x10},
     &score_thunk_b, &g_score_resume_b},
    {0x44EAA7, 0x44EABA, 7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xEE},
     &garrison_need_thunk, &g_garrison_need_resume},
    {0x44EEFE, 0x44EF19, 7, {0xB8, 0x55, 0x55, 0x55, 0x55, 0xF7, 0xE9},
     &garrison_left_thunk, &g_garrison_left_resume},
    {0x45201A, 0x452028, 7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xE9},
     &near_room_thunk, &g_near_room_resume},
    {0x4521E5, 0x4521EB, 6, {0x8D, 0x3C, 0x76, 0x8B, 0x34, 0x9A}, &region_men_thunk, &g_region_men_resume},
    {0x452273, 0x452281, 7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xE9},
     &region_room_thunk, &g_region_room_resume},
    {0x452800, 0x452805, 5, {0x8D, 0x0C, 0x49, 0x2B, 0xC8}, &excess_men_thunk, &g_excess_men_resume},
    {0x452809, 0x452817, 7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xE9}, &excess_thunk, &g_excess_resume},
    {0x45290F, 0x452914, 5, {0x8D, 0x04, 0x49, 0x2B, 0xF8}, &other_men_thunk, &g_other_men_resume},
    {0x452914, 0x452922, 7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xEF},
     &other_room_thunk, &g_other_room_resume},
};

// clang-format on

// MULSD XMM1,[0x00E45620]: the operand is relocated with the exe, so its last four bytes are filled in here.
constexpr uint32_t kThreeRva = 0xA45620;

constexpr uint32_t kUnitScanCallRva = 0x44B51B;
constexpr uint32_t kUnitScanRva = 0x451BD0;
constexpr uint32_t kGarrisonsCallRva = 0x45149D;
constexpr uint32_t kGarrisonsRva = 0x44E9F0;

struct SiteBytes {
    unsigned char bytes[8];

    explicit SiteBytes(const Site& site) {
        for (int i = 0; i < 8; ++i) {
            bytes[i] = site.bytes[i];
        }
        if (&site == &kSites[0]) {
            *reinterpret_cast<uint32_t*>(bytes + 4) = hooks::exe_addr(kThreeRva);
        }
    }
};

bool expect_call(uint32_t site_rva, uint32_t target_rva) {
    unsigned char call[5] = {0xE8};
    *reinterpret_cast<uint32_t*>(call + 1) = target_rva - (site_rva + 5);
    if (hooks::expect_bytes(hooks::exe_addr(site_rva), call, sizeof(call))) {
        return true;
    }
    log_off("%s: site %08X not recognised, off", kKey, hooks::listing_va(site_rva));
    return false;
}

bool sites_recognised() {
    for (const Site& site : kSites) {
        if (!hooks::expect_bytes(hooks::exe_addr(site.rva), SiteBytes(site).bytes, site.size)) {
            log_off("%s: site %08X not recognised, off", kKey, hooks::listing_va(site.rva));
            return false;
        }
    }
    return expect_call(kUnitScanCallRva, kUnitScanRva) && expect_call(kGarrisonsCallRva, kGarrisonsRva);
}

} // namespace

void install_ai_brigade_size(const Config& config) {
    if (!config.fix_ai_brigade_size) {
        logf("%s: disabled", kKey);
        return;
    }
    if (!sites_recognised()) {
        return;
    }
    g_unit_scan = hooks::exe_addr(kUnitScanRva);
    g_garrisons = hooks::exe_addr(kGarrisonsRva);
    bool written = hooks::redirect_call(hooks::exe_addr(kUnitScanCallRva), g_unit_scan,
                                        reinterpret_cast<uintptr_t>(&unit_scan_thunk)) &&
                   hooks::redirect_call(hooks::exe_addr(kGarrisonsCallRva), g_garrisons,
                                        reinterpret_cast<uintptr_t>(&garrisons_thunk));
    for (const Site& site : kSites) {
        *site.resume = hooks::exe_addr(site.resume_rva);
        written = written && hooks::jump_hook(hooks::exe_addr(site.rva), SiteBytes(site).bytes, site.size,
                                              reinterpret_cast<uintptr_t>(site.thunk));
    }
    if (!written) {
        log_off("%s: the game's code could not be written, only part of it is active", kKey);
        return;
    }
    logf("%s: active, the AI counts the men of a brigade by its max_strength, not as 3000", kKey);
}

} // namespace cp::features
