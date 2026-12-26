// fast_lender_search: what a country can still borrow, without reading its relation with every other one.
//
// Country_BorrowableMoney (0x00522CF0, stdcall 2: country, int64* out) adds up, over the living countries
// (world+0xADC), what each could lend. Its loop, 0x00522DD9-0x00522FF4, does this for each of them:
//
//   - nothing without an index (+0x20) or provinces (+0x9D8);
//   - for another country: nothing at war (relation+0x34, 0x00522E23) or when either is the rebels' "REB";
//   - finds the borrower's first loan from it (vector +0xE8C of loans, lender index at +0x0C): nothing when
//     that loan's byte +0x20 is 0;
//   - adds max(0, min(need - owed, free - reserve)): owed is the loan's int64 +0x18 (0 for the borrower itself),
//     free = (bank+0x10 - bank+0x18) * (modifiers+0x3C0 + 1000) / 1000, reserve the int64 at 0x0125DB68.
//
// The relation objects are scattered over the heap, one per pair, so reading +0x34 waits on RAM every time.
// The enemies are also in the borrower's own list, country+0xDA8 ({tag, index} pairs). Country_RebuildEnemies
// (0x00517AF0) fills it from relation+0x34, and everything that changes that field runs it afterwards for both
// countries: War_AddAttacker 0x00934280, War_AddDefender 0x00935390, War_RemoveAttacker 0x009351C0,
// War_RemoveDefender 0x00936070, and the end of a load (0x00662923). Relation_Reset (0x0092D620) also clears it,
// but 0x00517250 calls it only without a war, Country_Annex leaves its wars first, and Country_Reset
// (0x00503020) empties the list too. As a check, one country a day has its list compared with its relations;
// a difference turns the feature off for the session.
//
// Hook: a jump at 0x00522DD9, reached once per call when there is a living country. There ESI is the country,
// EBX the world, ECX 0, EAX the number of countries, and in the frame [EBP-0x18] is the int64 total (0),
// [EBP-0x20] the int64 need, [EBP-8] a scratch int that the loop writes before reading. The loop's results are
// the total and ESI: 0x00522FF4 goes on with those and sets every other register it reads. When sum_lenders
// declines, the original loop starts at 0x00522DE6 with the registers as they were.
//
// Same results: the terms are the same integers and the order of an integer sum does not matter.

#include "features/performance/lender_search.h"

#include <cstdint>

#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

namespace cp::features {

namespace {

using game::read32;
using game::read8;

constexpr uint32_t kSiteRva = 0x00122DD9;
constexpr unsigned char kSiteBytes[] = {0xEB, 0x0B, 0xEB, 0x03, 0x8D, 0x49, 0x00};
constexpr uint32_t kLoopRva = 0x00122DE6;
constexpr uint32_t kAfterLoopRva = 0x00122FF4;
constexpr uint32_t kReserveRva = 0x00E5DB68; // int64

constexpr uint32_t kCountryModifiers = 0xA60;
constexpr uint32_t kModifiersLoanFactor = 0x3C0; // thousandths over 1
constexpr uint32_t kCountryEnemies = 0xDA8;      // vector of {tag, index}
constexpr uint32_t kCountryEnemiesEnd = 0xDAC;
constexpr uint32_t kCountryBank = 0xE88;
constexpr uint32_t kCountryLoans = 0xE8C; // vector of loan pointers
constexpr uint32_t kCountryLoansEnd = 0xE90;
constexpr uint32_t kBankMoney = 0x10;
constexpr uint32_t kBankLent = 0x18;
constexpr uint32_t kLoanLender = 0x0C;
constexpr uint32_t kLoanOwed = 0x18;
constexpr uint32_t kLoanOpen = 0x20;
constexpr uint32_t kRelationWar = 0x34;
constexpr uint32_t kRebels = 'R' | 'E' << 8 | 'B' << 16; // the first three characters of the tag

constexpr uint32_t kMaxCountries = 2048;

uintptr_t g_loop = 0;
uintptr_t g_after_loop = 0;
bool g_active = false;
bool g_distrusted = false; // an enemy list differed from the relations
int32_t g_checked_day = -1;

inline int64_t read64(uintptr_t at) { return *reinterpret_cast<const int64_t*>(at); }
inline bool is_rebels(uintptr_t country) { return (read32(country + game::kCountryTag) & 0xFFFFFF) == kRebels; }

class IndexSet {
  public:
    void add(uint32_t index) {
        if (index < kMaxCountries) {
            bits_[index / 32] |= 1u << index % 32;
        }
    }
    bool has(uint32_t index) const { return (bits_[index / 32] >> index % 32 & 1) != 0; }

  private:
    uint32_t bits_[kMaxCountries / 32] = {};
};

void add_enemies(uintptr_t country, IndexSet& set) {
    uintptr_t end = read32(country + kCountryEnemiesEnd);
    for (uintptr_t it = read32(country + kCountryEnemies); it < end; it += 8) {
        set.add(read32(it + 4));
    }
}

bool enemies_match_relations(uintptr_t country) {
    IndexSet enemies;
    add_enemies(country, enemies);
    uintptr_t relations = read32(country + game::kCountryRelations);
    uint32_t count = static_cast<uint32_t>(game::country_count());
    for (uint32_t i = 1; i < count; i++) {
        if ((read32(read32(relations + i * 4) + kRelationWar) != 0) != enemies.has(i)) {
            return false;
        }
    }
    return true;
}

} // namespace

bool sum_lenders(uintptr_t country, const int64_t* need, int64_t* total) {
    uintptr_t world = game::world();
    if (g_distrusted || game::country_count() > kMaxCountries) {
        return false;
    }
    uint32_t* living = reinterpret_cast<uint32_t*>(read32(world + game::kWorldLiving));
    int count = static_cast<int>(read32(world + game::kWorldLiving + 4) - read32(world + game::kWorldLiving)) / 4;
    int32_t day = game::day(world);
    if (day != g_checked_day) {
        g_checked_day = day;
        uintptr_t checked = living[static_cast<uint32_t>(day) % count];
        if (!enemies_match_relations(checked)) {
            g_distrusted = true;
            log_off("fast_lender_search: the enemy list of country %u differs from its relations, off",
                    read32(checked + game::kCountryIndex));
            return false;
        }
    }

    const uint32_t self = read32(country + game::kCountryIndex);
    const bool rebels = is_rebels(country);
    IndexSet enemies, creditors;
    add_enemies(country, enemies);
    const uintptr_t loans = read32(country + kCountryLoans), loans_end = read32(country + kCountryLoansEnd);
    for (uintptr_t it = loans; it < loans_end; it += 4) {
        creditors.add(read32(read32(it) + kLoanLender));
    }
    const int64_t reserve = read64(hooks::exe_addr(kReserveRva));
    int64_t sum = 0;
    int last_modifier = 0; // most countries have the same one: divide once
    int64_t factor = 1 << 15;
    for (int i = 0; i < count; i++) {
        uintptr_t lender = living[i];
        uint32_t index = read32(lender + game::kCountryIndex);
        if (index >= kMaxCountries) {
            return false;
        }
        if (index == 0 || static_cast<int32_t>((read32(lender + game::kCountryProvincesEnd) -
                                                read32(lender + game::kCountryProvinces)) &
                                               ~3u) <= 0) {
            continue;
        }
        if (index != self && (rebels || enemies.has(index) || is_rebels(lender))) {
            continue;
        }
        int64_t most = *need;
        if (creditors.has(index)) {
            uintptr_t it = loans;
            while (read32(read32(it) + kLoanLender) != index) {
                it += 4;
            }
            uintptr_t loan = read32(it);
            if (read8(loan + kLoanOpen) == 0) {
                continue;
            }
            if (index != self) {
                most -= read64(loan + kLoanOwed);
            }
        }
        if (most <= 0) {
            continue;
        }
        int modifier = static_cast<int>(read32(read32(lender + kCountryModifiers) + kModifiersLoanFactor));
        if (modifier != last_modifier) {
            last_modifier = modifier;
            // the game's (x << 30) / (1000 << 15), x being a 32-bit sum
            int32_t thousandths = static_cast<int32_t>(static_cast<uint32_t>(modifier) + 1000);
            factor = static_cast<int64_t>(thousandths) * (1 << 15) / 1000;
        }
        uintptr_t bank = read32(lender + kCountryBank);
        int64_t unlent = static_cast<int64_t>(read64(bank + kBankMoney)) - read64(bank + kBankLent);
        int64_t free = (unlent * factor >> 15) - reserve;
        if (free > 0) {
            sum += free < most ? free : most;
        }
    }
    *total += sum;
    return true;
}

namespace {

int __stdcall sum_lenders_from_frame(uintptr_t country, const int64_t* need, int64_t* total) {
    return sum_lenders(country, need, total) ? 1 : 0;
}

__declspec(naked) void loop_thunk() {
    CP_SAVE_ALL
    __asm {
        lea eax, [ebp - 0x18]
        push eax                    ; total
        lea eax, [ebp - 0x20]
        push eax                    ; need
        push esi                    ; country
        call sum_lenders_from_frame
        mov dword ptr [ebp - 8], eax
    }
    CP_RESTORE_ALL
    __asm {
        cmp dword ptr [ebp - 8], 0
        je original
        jmp dword ptr [g_after_loop]
    original:
        jmp dword ptr [g_loop]
    }
}

} // namespace

bool lender_search_active() { return g_active; }

void install_lender_search(const Config& config) {
    if (!config.fast_lender_search) {
        logf("fast_lender_search: disabled");
        return;
    }
    g_loop = hooks::exe_addr(kLoopRva);
    g_after_loop = hooks::exe_addr(kAfterLoopRva);
    if (!hooks::jump_hook(hooks::exe_addr(kSiteRva), kSiteBytes, sizeof kSiteBytes,
                          reinterpret_cast<uintptr_t>(&loop_thunk))) {
        log_off("fast_lender_search: site %08X not recognised, off", hooks::listing_va(kSiteRva));
        return;
    }
    g_active = true;
    logf("fast_lender_search: active, wars are read from the borrower's list of enemies");
}

} // namespace cp::features
