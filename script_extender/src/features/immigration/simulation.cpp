#include "features/immigration/simulation.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <vector>

#include "features/immigration/cost.h"
#include "features/immigration/rules.h"
#include "features/immigration/sites.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"

// Migration: docs/re/systems/migration.md. All of it in the lockstep simulation, integers only.
//
// - The chance of a pop to leave. Three functions evaluate a chance table of g_popTypeDb and load the
//   result, in thousandths, with MOV EAX,[ESP+n]; CDQ:
//     0x00963E72 migration_chance (within the country), EDI = pop
//     0x00963FC7 emigration_chance (to another country), [EBP+8] = pop
//     0x009641C1 colonialmigration_chance, EBX = pop
//   The thunk loads it, passes it through changed_chance and does the CDQ.
// - Where the migrants go. Country_DailyUpdate gives every owned province a score for each group of migrants,
//   MOV [ESI+0x308],EAX with ESI = province and EAX = score: 0x00509964 within the country (group at
//   [EBP-0x24]) and 0x00509DC7 to the colonies (group at [EBP-0x10]). Migrants are shared out in proportion
//   to the positive ones, which the code after it adds up from EAX.
// - How well they work: in proportion to the administration spending paid (effect_of), from nothing to the
//   full weights. The chance to leave is weakened, and a share of the groups of migrants is directed. What
//   attracts (that share, and staying in a province that attracts) follows the steeper curve of attraction().

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

constexpr uint32_t kInternalChance = 0x00963E72;
constexpr unsigned char kInternalChanceBytes[] = {0x8B, 0x44, 0x24, 0x08, 0x99};
constexpr uint32_t kAbroadChance = 0x00963FC7;
constexpr unsigned char kAbroadChanceBytes[] = {0x8B, 0x44, 0x24, 0x0C, 0x99};
constexpr uint32_t kColonialChance = 0x009641C1;
constexpr unsigned char kColonialChanceBytes[] = {0x8B, 0x44, 0x24, 0x10, 0x99};
constexpr uint32_t kInternalScore = 0x00509964;
constexpr uint32_t kColonialScore = 0x00509DC7;
constexpr unsigned char kScoreBytes[] = {0x89, 0x86, 0x08, 0x03, 0x00, 0x00};

constexpr uint32_t kCultureGroup = 0x50;
constexpr uint32_t kGroupOverseas = 0x18; // u8 is_overseas
constexpr uint32_t kPopTypePull = 0xB4;   // the factor migration_target starts from, x1000
constexpr uint32_t kProvinceContinent = 0x16C;
constexpr int kScorePerPull = 100; // the engine's score of a pull of 0.001

uintptr_t g_internal_chance_back = 0;
uintptr_t g_abroad_chance_back = 0;
uintptr_t g_colonial_chance_back = 0;
uintptr_t g_internal_score_back = 0;
uintptr_t g_colonial_score_back = 0;

int __stdcall changed_chance(int chance, uintptr_t pop, Move move) {
    uintptr_t province = read<uintptr_t>(pop + game::kPopProvince);
    int country = province ? owner_of(province) : 0;
    const std::vector<Choice>& list = choices_of(country);
    if (list.empty()) {
        return chance;
    }
    Group group = group_of(pop, country);
    Situation s;
    for (const Choice& c : list) {
        if (!in_force(c, country)) {
            continue;
        }
        if (c.action == Action::kEmigrate) {
            bool here = c.province == province;
            bool covered = covers(c, group);
            s.province_emigrates = s.province_emigrates || here;
            s.sent = s.sent || (here && covered);
            s.sent_elsewhere = s.sent_elsewhere || (!here && covered);
        } else if (attracts(list, country, group, c)) {
            s.wanted_here = s.wanted_here || settles_in(c, group) == province;
            s.wanted_home = s.wanted_home || !colonial(c);
            s.wanted_colony = s.wanted_colony || colonial(c);
        }
    }
    int effect = effect_of(country);
    return weakened(chance, leave_chance(chance, move, s), s.wanted_here ? attraction(effect) : effect);
}

// The score of `province` for `migrants`, a group about to be settled in the country or in its colonies.
int __stdcall changed_score(int score, uintptr_t province, uintptr_t migrants, int to_colonies) {
    int country = owner_of(province);
    const std::vector<Choice>& list = choices_of(country);
    if (list.empty()) {
        return score;
    }
    Group group = group_of(migrants, country);
    uintptr_t from = read<uintptr_t>(migrants + game::kPopProvince);
    int day = read<int>(game::world() + game::kWorldDate) / 24;
    if (!follows(day, from ? read<int>(from + game::kProvinceId) : 0, group.culture, group.type,
                 attraction(effect_of(country)))) {
        return score;
    }
    bool here = false;
    bool elsewhere = false;
    for (const Choice& c : list) {
        if (!attracts(list, country, group, c) || colonial(c) != (to_colonies != 0)) {
            continue;
        }
        if (to_colonies) { // as Country_DailyUpdate: other continents are for the overseas culture groups
            uintptr_t culture = read<uintptr_t>(migrants + game::kPopCulture);
            if (!read<uint8_t>(read<uintptr_t>(culture + kCultureGroup) + kGroupOverseas) &&
                (!from ||
                 read<int>(from + kProvinceContinent) != read<int>(c.province + kProvinceContinent))) {
                continue;
            }
        }
        (settles_in(c, group) == province ? here : elsewhere) = true;
    }
    int plain = read<int>(read<uintptr_t>(migrants + game::kPopType) + kPopTypePull);
    return pull(score, std::clamp(plain, 0, kMaxPull / kScorePerPull) * kScorePerPull, here,
                sends_away(list, country, group, province), elsewhere);
}

__declspec(naked) void internal_chance_thunk() {
    __asm {
        mov eax, [esp + 8]
        SE_SAVE_ALL
        push 0
        push edi
        push eax
        call changed_chance
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        cdq
        jmp g_internal_chance_back
    }
}

__declspec(naked) void colonial_chance_thunk() {
    __asm {
        mov eax, [esp + 0x10]
        SE_SAVE_ALL
        push 1
        push ebx
        push eax
        call changed_chance
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        cdq
        jmp g_colonial_chance_back
    }
}

__declspec(naked) void abroad_chance_thunk() {
    __asm {
        mov eax, [esp + 0x0C]
        SE_SAVE_ALL
        push 2
        push dword ptr [ebp + 8]
        push eax
        call changed_chance
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        cdq
        jmp g_abroad_chance_back
    }
}
static_assert(static_cast<int>(Move::kInternal) == 0 && static_cast<int>(Move::kColonial) == 1 &&
                  static_cast<int>(Move::kAbroad) == 2,
              "the thunks push the numbers");

__declspec(naked) void internal_score_thunk() {
    __asm {
        SE_SAVE_ALL
        push 0
        push dword ptr [ebp - 0x24]
        push esi
        push eax
        call changed_score
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        mov [esi + 0x308], eax
        jmp g_internal_score_back
    }
}

__declspec(naked) void colonial_score_thunk() {
    __asm {
        SE_SAVE_ALL
        push 1
        push dword ptr [ebp - 0x10]
        push esi
        push eax
        call changed_score
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        mov [esi + 0x308], eax
        jmp g_colonial_score_back
    }
}

const JumpSite kSites[] = {
    {kInternalChance, kInternalChanceBytes, internal_chance_thunk, &g_internal_chance_back},
    {kAbroadChance, kAbroadChanceBytes, abroad_chance_thunk, &g_abroad_chance_back},
    {kColonialChance, kColonialChanceBytes, colonial_chance_thunk, &g_colonial_chance_back},
    {kInternalScore, kScoreBytes, internal_score_thunk, &g_internal_score_back},
    {kColonialScore, kScoreBytes, colonial_score_thunk, &g_colonial_score_back},
};

} // namespace

bool guides(int country, uintptr_t origin, uintptr_t destination, const Group& group) {
    const std::vector<Choice>& list = choices_of(country);
    if (list.empty() || effect_of(country) == 0) {
        return false;
    }
    return (owner_of(origin) == country && sends_away(list, country, group, origin)) ||
           std::any_of(list.begin(), list.end(), [&](const Choice& c) {
               return attracts(list, country, group, c) && settles_in(c, group) == destination;
           });
}

bool simulation_recognised() {
    return recognised(kSites);
}

bool hook_simulation() {
    return hook(kSites);
}

} // namespace se::features::immigration
