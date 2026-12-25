#include "features/change_country_name.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>

#include "game/choice_effect.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Country names: docs/re/systems/country-names.md.
//
// - The game keeps the names and the adjectives of every country already localised, in two tables by
//   government and country index (g_countryNames, g_countryAdjectives). Only three functions hand them out;
//   each builds a std::string in uninitialised memory, returns it in EAX and leaves its stack arguments to
//   the caller:
//     Country_NameByIndex       0x0055C8A0  EAX = out, (tag, index)
//     Country_NameForGovernment 0x0055C910  ECX = out, (government, tag, index); also called directly
//     Country_AdjectiveByIndex  0x0055CA60  ESI = out, (tag, index)
//   The first also covers the countries past the tables (index >= 0x00F20BF8), named after a region.
// - Each entry (0x0055C8A0 `55 8B EC 51 56`, the others `55 8B EC 6A FF`) jumps to a thunk: for a country
//   with a chosen name it builds that text in the same `out` and returns it; every other country goes to
//   the original.
// - The effect keeps the choice as the country flag `se_name_<key>` (game/choice_effect.h); it is read back
//   per country when a text is asked for, and again after a load.
// Display only: the effect changes nothing but a country flag, the same on every machine.

namespace se::features {

namespace {

using game::GameString;
using game::read;

constexpr const char* kFlagPrefix = "se_name_";
constexpr const char* kAdjectiveSuffix = "_ADJ"; // as the game's own keys: TAG_ADJ, TAG_government_ADJ

constexpr uint32_t kNameByIndex = 0x0055C8A0;
constexpr unsigned char kNameByIndexEntry[] = {0x55, 0x8B, 0xEC, 0x51, 0x56};
constexpr uint32_t kNameForGovernment = 0x0055C910;
constexpr uint32_t kAdjectiveByIndex = 0x0055CA60;
constexpr unsigned char kSehEntry[] = {0x55, 0x8B, 0xEC, 0x6A, 0xFF}; // both of the above
uintptr_t g_name_trampoline = 0;
uintptr_t g_government_name_trampoline = 0;
uintptr_t g_adjective_trampoline = 0;
extern game::ChoiceEffect g_effect;

// The chosen texts of a country; empty = the government's.
struct CountryName {
    std::string name;
    std::string adjective;
};

// Function-local: first used from a hook, never under the loader lock (docs/CODING.md, 1).
game::ChoiceCache<CountryName>& cache() {
    static game::ChoiceCache<CountryName> v;
    return v;
}

// `value` when it can be a localisation key kept in a flag name (letters, digits and '_'), else empty.
std::string normalise(const std::string& given) {
    std::string value = given;
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    for (char c : value) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) {
            return {};
        }
    }
    return value;
}

CountryName read_choice(uintptr_t country) {
    CountryName c;
    std::vector<std::string> flags = game::flags_with_prefix(country, kFlagPrefix);
    if (flags.empty()) {
        return c;
    }
    std::string key = flags.front().substr(std::strlen(kFlagPrefix));
    std::string adjective_key = key + kAdjectiveSuffix;
    auto texts = game::read_localisation({key, adjective_key});
    c.name = texts[key].empty() ? key : texts[key];
    c.adjective = texts[adjective_key];
    if (texts[key].empty()) {
        report_once(g_effect, "no localisation for " + key + "; the key is shown");
    }
    if (c.adjective.empty()) {
        report_once(g_effect,
                    "no localisation for " + adjective_key + "; the government's adjective is kept");
    }
    return c;
}

// Builds the chosen name (or adjective) of the country `index` in `out`; false for the game's own text.
bool chosen_text(uintptr_t out, int index, bool adjective) {
    if (index <= 0 || index >= game::country_count()) {
        return false;
    }
    uintptr_t country = game::country(index);
    if (!country) {
        return false;
    }
    auto lock = cache().lock();
    const CountryName& c = cache().get(index, country, read_choice);
    const std::string& text = adjective ? c.adjective : c.name;
    if (text.empty()) {
        return false;
    }
    game::construct_string(out, text);
    return true;
}

int __stdcall chosen_name(uintptr_t out, int index) {
    return chosen_text(out, index, false);
}
int __stdcall chosen_adjective(uintptr_t out, int index) {
    return chosen_text(out, index, true);
}

// Country_NameByIndex's entry: EAX = out, (tag, index); returns out in EAX, plain RET.
__declspec(naked) void name_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [esp + SE_SAVED_ALL_BYTES + 8]
        push eax
        call chosen_name
        test eax, eax
        jz vanilla
        SE_RESTORE_ALL
        ret
    vanilla:
        SE_RESTORE_ALL
        jmp g_name_trampoline
    }
}

// Country_NameForGovernment's entry: ECX = out, (government, tag, index); returns out in EAX, plain RET.
__declspec(naked) void government_name_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [esp + SE_SAVED_ALL_BYTES + 12]
        push ecx
        call chosen_name
        test eax, eax
        jz vanilla
        SE_RESTORE_ALL
        mov eax, ecx
        ret
    vanilla:
        SE_RESTORE_ALL
        jmp g_government_name_trampoline
    }
}

// Country_AdjectiveByIndex's entry: ESI = out, (tag, index); returns out in EAX, plain RET.
__declspec(naked) void adjective_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [esp + SE_SAVED_ALL_BYTES + 8]
        push esi
        call chosen_adjective
        test eax, eax
        jz vanilla
        SE_RESTORE_ALL
        mov eax, esi
        ret
    vanilla:
        SE_RESTORE_ALL
        jmp g_adjective_trampoline
    }
}

std::string title(const std::string& value) {
    std::string key = normalise(value);
    return key.empty() ? value : game::localised(key);
}

void forget(int index) {
    cache().forget(index);
}

game::ChoiceEffect g_effect = {
    .keyword = "change_country_name",
    .flag_prefix = kFlagPrefix,
    .flag_value = &normalise,
    .expected = "a localisation key (letters, digits and _)",
    .default_text = "SE_CHANGE_COUNTRY_NAME_DEFAULT_EFFECT",
    .text = "SE_CHANGE_COUNTRY_NAME_EFFECT",
    .placeholder = "$NAME$",
    .title = &title,
    .forget = &forget,
};

struct Site {
    uint32_t va;
    const unsigned char* entry;
    uintptr_t target;
    uintptr_t& trampoline;
};
constexpr size_t kEntryBytes = 5;
static_assert(sizeof(kNameByIndexEntry) == kEntryBytes && sizeof(kSehEntry) == kEntryBytes);

} // namespace

void install_change_country_name(const Config& config) {
    if (!config.change_country_name) {
        logf("change_country_name: disabled");
        return;
    }
    const Site sites[] = {
        {kNameByIndex, kNameByIndexEntry, reinterpret_cast<uintptr_t>(&name_thunk), g_name_trampoline},
        {kNameForGovernment, kSehEntry, reinterpret_cast<uintptr_t>(&government_name_thunk),
         g_government_name_trampoline},
        {kAdjectiveByIndex, kSehEntry, reinterpret_cast<uintptr_t>(&adjective_thunk), g_adjective_trampoline},
    };
    for (const Site& site : sites) {
        uintptr_t at = hooks::exe_va(site.va);
        if (!hooks::expect_bytes(at, site.entry, kEntryBytes)) {
            log_off("change_country_name: site %08X not recognised, off", site.va);
            return;
        }
        if (!(site.trampoline = hooks::make_trampoline(at, kEntryBytes))) {
            log_off("change_country_name: site %08X could not be copied, off", site.va);
            return;
        }
    }
    if (!game::install_choice_effect(g_effect)) {
        return;
    }
    for (const Site& site : sites) {
        if (!hooks::jump_hook(hooks::exe_va(site.va), site.entry, kEntryBytes, site.target)) {
            logf("change_country_name: site %08X could not be hooked; the texts it gives do not change",
                 site.va);
        }
    }
    logf("change_country_name: active, change_country_name = KEY names the country with KEY and KEY_ADJ");
}

} // namespace se::features
