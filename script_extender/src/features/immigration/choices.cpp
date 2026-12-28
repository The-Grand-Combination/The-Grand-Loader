#include "features/immigration/choices.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>

#include "game/command.h"
#include "game/country_choice.h"
#include "game/objects.h"
#include "game/script.h"
#include "hooks/memory.h"
#include "log.h"

// Commands: docs/re/systems/diplomacy.md ("Commands").
//
// Where the choices live
// - One country flag per choice, `se_di_<a|e>_<province>_<target>`, so the save holds them. The choice is
//   for that province alone and is in force while the country owns it. The flags are read into g_choices when
//   a game is entered (features/direct_immigration.cpp) and when set_country_flag or clr_country_flag runs on
//   one of them, for an order of ours or from a script; all on the main thread, while no worker runs.
//   Everything else only reads g_choices: DayTick computes the pops' chances on several threads.
//
// The order
// - CConquerProvinceCommand (vtable 0x00DFC6E4, 0x48 bytes) is registered in every copy of the game, travels
//   as `province` (+0x3C, "%d") and `country` (+0x40 tag, +0x44 index), and vanilla never sends it. Its
//   Execute slot (6) runs ours when +0x3C has bit 30 set (rules.h), which no province id has, and the
//   original otherwise. Every check is made there again, on every machine.

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

constexpr const char* kFlagPrefix = "se_di_";
constexpr const char* kCulturePrefix = "culture_";
constexpr const char* kPopTypePrefix = "pop_";
constexpr const char* kAcceptedName = "accepted";
constexpr const char* kUnacceptedName = "unaccepted";

// The order's command
constexpr uint32_t kConquerVtable = 0x00DFC6E4;
constexpr uint32_t kConquerCtor = 0x004A4160; // stdcall (this) RET 4 -> this
constexpr uint32_t kConquerExecute = 0x004A4210;
constexpr uint32_t kConquerSize = 0x48;
constexpr uint32_t kExecuteSlot = 6 * 4;
constexpr uint32_t kCommandProvince = 0x3C;
constexpr uint32_t kCommandTag = 0x40;
constexpr uint32_t kCommandIndex = 0x44;

// Objects only this feature reads
constexpr uint32_t kCultureDb =
    0x012587E8; // hash by name: +4 bucket count, +8 buckets, nodes {CCulture*, next}
constexpr uint32_t kCultureIndex = 0x08;
constexpr uint32_t kPopTypeIndex = 0x28;        // its place in g_popTypeDb and in CProvince+0x194
constexpr uint32_t kPopTypeCapitalOnly = 0x3EC; // u8 state_capital_only
constexpr uint32_t kCountryFocuses = 0x1488;    // national focuses it has, used or not
constexpr uint32_t kStateCapital = 0x268;       // province id
constexpr int kChoicesPerFocus = 2;

// Execute of CSetCountryFlagEffect and CClrCountryFlagEffect: thiscall (scope, ?) RET 8, six bytes of whole
// instructions. Hooked at the entry and not in the vtable, whose clr slot the Performance Patch replaces.
constexpr uint32_t kSetFlagExecute = 0x008829E0;
constexpr unsigned char kSetFlagBytes[] = {0x55, 0x8B, 0xEC, 0x83, 0xEC, 0x08};
constexpr uint32_t kClrFlagExecute = 0x00882A40;
constexpr unsigned char kClrFlagBytes[] = {0x55, 0x8B, 0xEC, 0x8D, 0x51, 0x20};
using FlagExecuteFn = void(__fastcall*)(uintptr_t effect, void*, uintptr_t scope, int);
FlagExecuteFn g_set_flag = nullptr;
FlagExecuteFn g_clr_flag = nullptr;

// By country index. Written on the main thread only (see above).
std::vector<std::vector<Choice>>& choices() {
    static std::vector<std::vector<Choice>> v;
    return v;
}

bool g_log = false;
unsigned g_version = 0;

// --- Reading the world ----------------------------------------------------------------------------------

uintptr_t province_by_id(int id) {
    uintptr_t world = game::world();
    if (!world || id <= 0) {
        return 0;
    }
    game::Range all = game::vector_at(world + game::kWorldProvinces);
    return static_cast<size_t>(id) < all.size() ? all.begin[id] : 0;
}

bool accepted(int country, uintptr_t culture) {
    uintptr_t c = game::country(country);
    if (culture == read<uintptr_t>(c + game::kCountryPrimary)) {
        return true;
    }
    for (uintptr_t node = read<uintptr_t>(c + game::kCountryAccepted); node;
         node = read<uintptr_t>(node + 8)) {
        if (read<uintptr_t>(node) == culture) {
            return true;
        }
    }
    return false;
}

int index_of(Target target, uintptr_t object) {
    switch (target) {
    case Target::kCulture:
        return read<int>(object + kCultureIndex);
    case Target::kPopType:
        return read<int>(object + kPopTypeIndex);
    default:
        return 0;
    }
}

// --- Flags ----------------------------------------------------------------------------------------------

// A culture by its index, or by its script name when `name` is not null; 0 when there is none.
uintptr_t find_culture(int index, const std::string* name) {
    uintptr_t db = read<uintptr_t>(hooks::exe_va(kCultureDb));
    if (!db) {
        return 0;
    }
    uint32_t buckets = read<uint32_t>(db + 4);
    uintptr_t table = read<uintptr_t>(db + 8);
    for (uint32_t b = 0; table && b < buckets; ++b) {
        for (uintptr_t node = read<uintptr_t>(table + b * 4); node; node = read<uintptr_t>(node + 4)) {
            uintptr_t culture = read<uintptr_t>(node);
            if (name ? GameString::copy(culture + game::kCultureName) == *name
                     : read<int>(culture + kCultureIndex) == index) {
                return culture;
            }
        }
    }
    return 0;
}

uintptr_t find_pop_type(int index, const std::string* name) {
    uintptr_t db = read<uintptr_t>(hooks::exe_va(game::kPopTypeDb));
    if (!db) {
        return 0;
    }
    game::Range types = game::vector_at(db + game::kPopTypeDbTypes);
    for (size_t i = 1; i < types.size(); ++i) { // 0 is the engine's null_pop
        if (name ? GameString::copy(types.begin[i] + game::kPopTypeName) == *name
                 : read<int>(types.begin[i] + kPopTypeIndex) == index) {
            return types.begin[i];
        }
    }
    return 0;
}

// The end of the flag's name for a target; empty when its object does not exist.
std::string target_name(Target target, int object) {
    switch (target) {
    case Target::kAccepted:
        return kAcceptedName;
    case Target::kUnaccepted:
        return kUnacceptedName;
    case Target::kCulture: {
        uintptr_t culture = find_culture(object, nullptr);
        return culture ? kCulturePrefix + GameString::copy(culture + game::kCultureName) : std::string();
    }
    default: {
        uintptr_t type = find_pop_type(object, nullptr);
        return type ? kPopTypePrefix + GameString::copy(type + game::kPopTypeName) : std::string();
    }
    }
}

bool parse_target(const std::string& name, Choice& out) {
    out.object = 0;
    if (name == kAcceptedName || name == kUnacceptedName) {
        out.target = name == kAcceptedName ? Target::kAccepted : Target::kUnaccepted;
        return true;
    }
    if (name.rfind(kCulturePrefix, 0) == 0) {
        std::string culture_name = name.substr(std::strlen(kCulturePrefix));
        uintptr_t culture = find_culture(0, &culture_name);
        out.target = Target::kCulture;
        out.object = culture ? read<int>(culture + kCultureIndex) : 0;
        return culture != 0;
    }
    if (name.rfind(kPopTypePrefix, 0) == 0) {
        std::string type_name = name.substr(std::strlen(kPopTypePrefix));
        uintptr_t type = find_pop_type(0, &type_name);
        out.target = Target::kPopType;
        out.object = type ? read<int>(type + kPopTypeIndex) : 0;
        return type != 0;
    }
    return false;
}

// `se_di_<a|e>_<province>_<target>`; false when the mod no longer has what it names.
bool parse_flag(const std::string& flag, Choice& out) {
    std::string rest = flag.substr(std::strlen(kFlagPrefix));
    if (rest.size() < 4 || (rest[0] != 'a' && rest[0] != 'e') || rest[1] != '_') {
        return false;
    }
    size_t end = rest.find('_', 2);
    if (end == std::string::npos) {
        return false;
    }
    out.action = rest[0] == 'a' ? Action::kAttract : Action::kEmigrate;
    out.province = province_by_id(std::atoi(rest.substr(2, end - 2).c_str()));
    out.flag = flag;
    return out.province != 0 && parse_target(rest.substr(end + 1), out);
}

void read_choices(int country) {
    std::vector<Choice>& list = choices()[static_cast<size_t>(country)];
    list.clear();
    uintptr_t c = game::country(country);
    if (!c) {
        return;
    }
    for (const std::string& flag : game::flags_with_prefix(c, kFlagPrefix)) {
        Choice choice;
        if (parse_flag(flag, choice)) {
            list.push_back(choice);
        }
    }
}

// After a flag effect: the country's choices again when the flag is one of ours.
void flag_changed(uintptr_t effect, uintptr_t scope) {
    const char* name = reinterpret_cast<const GameString*>(effect + game::kEffectName)->c_str();
    int country = read<int>(scope + game::kScopeCountryIndex);
    if (std::strncmp(name, kFlagPrefix, std::strlen(kFlagPrefix)) == 0 && country > 0 &&
        static_cast<size_t>(country) < choices().size()) {
        read_choices(country);
        ++g_version;
    }
}

void __fastcall set_flag(uintptr_t effect, void*, uintptr_t scope, int arg) {
    g_set_flag(effect, nullptr, scope, arg);
    flag_changed(effect, scope);
}

void __fastcall clr_flag(uintptr_t effect, void*, uintptr_t scope, int arg) {
    g_clr_flag(effect, nullptr, scope, arg);
    flag_changed(effect, scope);
}

// --- The order ------------------------------------------------------------------------------------------

void clear_flag(int country, const Choice& choice) {
    game::set_country_flag(country, choice.flag, false);
}

// Runs on every machine, on the same tick. Returns what happened, for the log.
const char* apply(const Order& order, int country) {
    if (country <= 0 || country >= game::country_count() ||
        static_cast<size_t>(country) >= choices().size() || !game::country(country)) {
        return "refused: no such country";
    }
    if (order.operation == Operation::kClearAll) { // the choices of lost provinces too
        const std::vector<Choice> all = choices_of(country);
        for (const Choice& c : all) {
            clear_flag(country, c);
        }
        read_choices(country);
        ++g_version;
        return "done";
    }
    uintptr_t province = province_by_id(order.province);
    if (!province || owner_of(province) != country || !read<uintptr_t>(province + game::kProvinceState)) {
        return "refused: not a province of the country";
    }
    const std::vector<Choice> list = choices_of(country); // a copy: the flags change below
    int count = 0;
    bool already = false;
    for (const Choice& c : list) {
        bool same = c.province == province && c.target == order.target && c.object == order.object;
        if (!in_force(c, country) || (order.operation == Operation::kClear && c.province == province) ||
            (order.operation == Operation::kRemove && same && c.action == order.action) ||
            (order.operation == Operation::kAdd && same && c.action != order.action)) {
            clear_flag(country, c); // of a lost province, removed, or the opposite of what is asked now
            continue;
        }
        ++count;
        already = already || (same && c.action == order.action);
    }
    const char* result = "done";
    if (order.operation == Operation::kAdd && !already) {
        std::string target = target_name(order.target, order.object);
        if (target.empty()) {
            result = "refused: unknown culture or pop type";
        } else if (count >= limit(country)) {
            result = "refused: every choice is in use";
        } else {
            game::set_country_flag(country,
                                   std::string(kFlagPrefix) +
                                       (order.action == Action::kAttract ? "a_" : "e_") +
                                       std::to_string(order.province) + "_" + target,
                                   true);
        }
    }
    read_choices(country);
    ++g_version;
    return result;
}

using ExecuteFn = void(__fastcall*)(uintptr_t, void*);

// CConquerProvinceCommand slot 6.
void __fastcall execute(uintptr_t command, void*) {
    int value = read<int>(command + kCommandProvince);
    if (!is_order(value)) {
        reinterpret_cast<ExecuteFn>(hooks::exe_va(kConquerExecute))(command, nullptr);
        return;
    }
    Order order;
    int country = read<int>(command + kCommandIndex);
    const char* result = decode(value, order) ? apply(order, country) : "refused: not understood";
    if (g_log) {
        logf("direct_immigration: order %08X of country %d: %s; %d of %d choices in use", value, country,
             result, used(country), country > 0 && country < game::country_count() ? limit(country) : 0);
    }
}

} // namespace

// --- What the choices say -------------------------------------------------------------------------------

const std::vector<Choice>& choices_of(int country) {
    static const std::vector<Choice> kNone;
    const auto& all = choices();
    return country > 0 && static_cast<size_t>(country) < all.size() ? all[static_cast<size_t>(country)]
                                                                    : kNone;
}

int owner_of(uintptr_t province) {
    return read<int>(province + game::kProvinceOwner);
}

bool in_force(const Choice& choice, int country) {
    return owner_of(choice.province) == country &&
           read<uintptr_t>(choice.province + game::kProvinceState) != 0;
}

bool colonial(const Choice& choice) {
    return read<int>(read<uintptr_t>(choice.province + game::kProvinceState) + game::kStateColonyStatus) > 0;
}

bool covers(const Choice& choice, const Group& group) {
    switch (choice.target) {
    case Target::kAccepted:
        return group.accepted;
    case Target::kUnaccepted:
        return !group.accepted;
    case Target::kCulture:
        return choice.object == group.culture;
    default:
        return choice.object == group.type;
    }
}

bool sends_away(const std::vector<Choice>& list, int country, const Group& group, uintptr_t province) {
    return std::any_of(list.begin(), list.end(), [&](const Choice& c) {
        return c.action == Action::kEmigrate && c.province == province && covers(c, group) &&
               in_force(c, country);
    });
}

// Where the migrants of `group` settle for a choice that attracts them: the province, but for the pop types
// the engine settles in state capitals only (state_capital_only) the capital of its state.
uintptr_t settles_in(const Choice& c, const Group& group) {
    if (!group.capital_only) {
        return c.province;
    }
    uintptr_t state = read<uintptr_t>(c.province + game::kProvinceState);
    uintptr_t capital = state ? province_by_id(read<int>(state + kStateCapital)) : 0;
    return capital ? capital : c.province;
}

// A province that sends a group away does not attract it, whatever else is chosen there.
bool attracts(const std::vector<Choice>& list, int country, const Group& group, const Choice& c) {
    return c.action == Action::kAttract && covers(c, group) && in_force(c, country) &&
           !sends_away(list, country, group, settles_in(c, group));
}

Group group_of(uintptr_t pop, int country) {
    uintptr_t culture = read<uintptr_t>(pop + game::kPopCulture);
    uintptr_t type = read<uintptr_t>(pop + game::kPopType);
    return {read<int>(culture + kCultureIndex), read<int>(type + kPopTypeIndex), accepted(country, culture),
            read<uint8_t>(type + kPopTypeCapitalOnly) != 0};
}

bool is_chosen(int country, uintptr_t province, Action action, Target target, uintptr_t object) {
    int index = index_of(target, object);
    const std::vector<Choice>& list = choices_of(country);
    return std::any_of(list.begin(), list.end(), [&](const Choice& c) {
        return c.province == province && c.action == action && c.target == target && c.object == index &&
               in_force(c, country);
    });
}

bool any_chosen(int country, uintptr_t province) {
    const std::vector<Choice>& list = choices_of(country);
    return std::any_of(list.begin(), list.end(),
                       [&](const Choice& c) { return c.province == province && in_force(c, country); });
}

int used(int country) {
    const std::vector<Choice>& list = choices_of(country);
    return static_cast<int>(
        std::count_if(list.begin(), list.end(), [&](const Choice& c) { return in_force(c, country); }));
}

int limit(int country) {
    uintptr_t c = game::country(country);
    return c ? std::max(read<int>(c + kCountryFocuses), 0) * kChoicesPerFocus : 0;
}

unsigned version() {
    return g_version;
}

void request(Operation operation, Action action, Target target, uintptr_t object, uintptr_t province) {
    int index = index_of(target, object);
    int value = encode({operation, action, target, index, read<int>(province + game::kProvinceId)});
    uintptr_t session = game::command_session();
    if (!value || !session) {
        logf("direct_immigration: the order could not be sent (%s)", value ? "no session" : "out of range");
        return;
    }
    using Ctor = uintptr_t(__stdcall*)(void*);
    auto ctor = reinterpret_cast<Ctor>(hooks::exe_va(kConquerCtor));
    uintptr_t command = ctor(game::game_new(kConquerSize));
    *reinterpret_cast<int*>(command + kCommandProvince) = value;
    *reinterpret_cast<uint32_t*>(command + kCommandTag) =
        read<uint32_t>(game::world() + game::kWorldPlayerTag);
    *reinterpret_cast<int*>(command + kCommandIndex) = game::player_index();
    game::post_command(session, command);
}

void read_all_choices() {
    int count = game::country_count();
    choices().assign(static_cast<size_t>(std::max(count, 0)), {});
    size_t found = 0;
    if (game::world()) {
        for (int i = 1; i < count; ++i) {
            read_choices(i);
            found += choices_of(i).size();
        }
    }
    ++g_version;
    if (g_log) {
        logf("direct_immigration: %u choices read from the countries' flags", static_cast<unsigned>(found));
    }
}

bool order_recognised() {
    if (read<uintptr_t>(hooks::exe_va(kConquerVtable) + kExecuteSlot) != hooks::exe_va(kConquerExecute)) {
        log_off("direct_immigration: the command at %08X is not recognised, off", kConquerVtable);
        return false;
    }
    if (!hooks::expect_bytes(hooks::exe_va(kSetFlagExecute), kSetFlagBytes, sizeof(kSetFlagBytes)) ||
        !hooks::expect_bytes(hooks::exe_va(kClrFlagExecute), kClrFlagBytes, sizeof(kClrFlagBytes))) {
        log_off("direct_immigration: site %08X or %08X not recognised, off", kSetFlagExecute, kClrFlagExecute);
        return false;
    }
    return true;
}

bool hook_order(bool log) {
    g_log = log;
    uintptr_t set = hooks::exe_va(kSetFlagExecute);
    uintptr_t clr = hooks::exe_va(kClrFlagExecute);
    g_set_flag = reinterpret_cast<FlagExecuteFn>(hooks::make_trampoline(set, sizeof(kSetFlagBytes)));
    g_clr_flag = reinterpret_cast<FlagExecuteFn>(hooks::make_trampoline(clr, sizeof(kClrFlagBytes)));
    if (!g_set_flag || !g_clr_flag ||
        !hooks::jump_hook(set, kSetFlagBytes, sizeof(kSetFlagBytes), reinterpret_cast<uintptr_t>(&set_flag)) ||
        !hooks::jump_hook(clr, kClrFlagBytes, sizeof(kClrFlagBytes), reinterpret_cast<uintptr_t>(&clr_flag))) {
        return false;
    }
    return hooks::replace_pointer(hooks::exe_va(kConquerVtable) + kExecuteSlot,
                                  hooks::exe_va(kConquerExecute), reinterpret_cast<uintptr_t>(&execute));
}

} // namespace se::features::immigration
