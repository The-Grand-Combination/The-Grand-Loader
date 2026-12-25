#include "features/immigration/arrows.h"

#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <map>
#include <string>
#include <tuple>
#include <utility>
#include <vector>

#include "features/immigration/choices.h"
#include "features/immigration/simulation.h"
#include "game/gui.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Arrows: docs/re/systems/map-modes.md ("Arrows"). Migration: docs/re/systems/migration.md.
//
// What moved
// - Country_DailyUpdate (0x005091A0) settles each group of migrants with Migration_Distribute (0x004BA430,
//   thiscall (destination; pop, count) RET 8). Its four CALLs there, 0x00509A78 and 0x00509ACD (within the
//   country, and arrivals from abroad) and 0x00509ED8 and 0x00509F24 (to the colonies), note the transfer
//   first: pop+0x64 is the province the group comes from. The simulation is only read, never written: what is
//   noted is of the local player's country, is in no save and differs between machines.
// - The groups for the colonies are merged by type, culture and religion, whatever their province, and +0x64
//   is only the last one's. So the CALL that adds a pop to them, 0x00958014 in Pop_MonthlyUpdate
//   (Country_AddColonialMigrants, 0x00534930, stdcall (country, pop, count) RET 0xC), notes each origin, and
//   what settles is split among them.
//
// The arrows
// - Updated after CInGameIdler_ProcessMapDirty (0x00654530, ESI = idler, plain RET; its one CALL at
//   0x006555E8, once per frame of a game). They are in the scene of the unit arrows (mapView+0x8F4), so the
//   map hides them with those when the camera is far.
// - The ones of the unit movement, with the recruitment and migration map modes' own functions:
//   MapView_AddArrow (0x00645A20) and MapView_ClearArrows (0x006458D0). The latter deletes every arrow of the
//   list at mapView+0x3A48, which those map modes fill and every map mode change clears. So ours are drawn
//   only while the list is empty, and cleared only while it holds exactly ours.
// - The arrow type is the mod's "seMigrantArrow" (the unit arrow at a quarter of its opacity); without it,
//   moveArrow. The engine does not check that a type exists, so it is looked up first (ObjectTypeDb_Find,
//   0x005C2AD0, EAX = table, stack (name) RET 4).

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

constexpr uint32_t kDistribute = 0x004BA430;
constexpr uint32_t kDistributeCalls[] = {0x00509A78, 0x00509ACD};
constexpr uint32_t kColonialDistributeCalls[] = {0x00509ED8, 0x00509F24};
constexpr uint32_t kAddColonial = 0x00534930;
constexpr uint32_t kAddColonialCall = 0x00958014;

constexpr uint32_t kMapDirty = 0x00654530;
constexpr uint32_t kMapDirtyCall = 0x006555E8;
constexpr uint32_t kAddArrow = 0x00645A20;    // thiscall (origin; mapView, path, std::string type) RET 0x24
constexpr uint32_t kClearArrows = 0x006458D0; // stdcall (mapView) RET 4
constexpr uint32_t kFindObjectType = 0x005C2AD0;
constexpr uint32_t kIdlerMapView = 0x38; // vt slots
constexpr uint32_t kIdlerRenderer = 0x40;
constexpr uint32_t kMapViewArrows = 0x3A48; // vector<CUnitArrow*>
constexpr uint32_t kRendererArrowTypes = 0x6BCF0;

constexpr uint32_t kPopReligion = 0x70;

constexpr const char* kArrowType = "seMigrantArrow";
constexpr const char* kVanillaArrowType = "moveArrow";
constexpr size_t kMaxArrows = 64; // the largest transfers
constexpr int kDaysShown = 31;    // each pop moves once a month
constexpr int kDaysPerUpdate = 7; // each update builds every arrow again

// The path MapView_AddArrow copies: a game list of province ids.
struct PathNode {
    int province;
    PathNode* prev;
    PathNode* next;
    uint32_t deleted;
};
struct Path {
    PathNode* head;
    PathNode* tail;
    int count;
    uint32_t iterating;
};

struct Transfer {
    int64_t people = 0;
    int day = 0; // the last one
    Group group = {};
};

using Key = std::tuple<int, int, int, int>; // origin, destination, culture, pop type
using Pair = std::pair<int, int>;           // origin, destination

std::map<Key, Transfer>& transfers() {
    static std::map<Key, Transfer> v;
    return v;
}

// Where the colonial migrants not settled yet come from. A group is settled whole, in several calls, before
// the pops of the next day join it.
using ColonialKey = std::tuple<uintptr_t, uintptr_t, uintptr_t>; // CCulture*, CPopType*, religion
struct ColonialGroup {
    std::map<uintptr_t, int64_t> origins; // people by CProvince*
    int64_t people = 0;
    bool settled = false;
};

std::map<ColonialKey, ColonialGroup>& colonial_groups() {
    static std::map<ColonialKey, ColonialGroup> v;
    return v;
}

ColonialKey colonial_key(uintptr_t pop) {
    return {read<uintptr_t>(pop + game::kPopCulture), read<uintptr_t>(pop + game::kPopType),
            read<uintptr_t>(pop + kPopReligion)};
}

// The arrows on the map, and what they were made for.
struct Drawn {
    std::vector<uintptr_t> arrows;
    std::vector<Pair> pairs;
    std::vector<Pair> wanted;
    unsigned version = 0;
    int period = 0; // of kDaysPerUpdate
};

Drawn& drawn() {
    static Drawn v;
    return v;
}

bool g_installed = false;
uintptr_t g_distribute = 0;
uintptr_t g_add_colonial = 0;
uintptr_t g_prev_map_dirty = 0;

int today() {
    return read<int>(game::world() + game::kWorldDate) / 24;
}

void note(int country, uintptr_t origin, uintptr_t destination, const Group& group, int64_t people) {
    if (people <= 0 || !origin || origin == destination || !guides(country, origin, destination, group)) {
        return;
    }
    Transfer& t = transfers()[{read<int>(origin + game::kProvinceId),
                               read<int>(destination + game::kProvinceId), group.culture, group.type}];
    t.people += people;
    t.day = today();
    t.group = group;
}

void __stdcall on_distribute(uintptr_t destination, uintptr_t pop, int count, int colonial) {
    int country = game::player_index();
    if (country <= 0 || read<int>(destination + game::kProvinceOwner) != country) {
        return;
    }
    Group group = group_of(pop, country);
    if (!colonial) {
        note(country, read<uintptr_t>(pop + game::kPopProvince), destination, group, count);
        return;
    }
    auto it = colonial_groups().find(colonial_key(pop));
    if (it == colonial_groups().end() || it->second.people <= 0) {
        return;
    }
    it->second.settled = true;
    for (const auto& [origin, people] : it->second.origins) {
        note(country, origin, destination, group, count * people / it->second.people);
    }
}

void __stdcall on_add_colonial(uintptr_t country, uintptr_t pop, int count) {
    uintptr_t origin = read<uintptr_t>(pop + game::kPopProvince);
    if (count <= 0 || !origin || read<int>(country + game::kCountryIndex) != game::player_index()) {
        return;
    }
    ColonialGroup& group = colonial_groups()[colonial_key(pop)];
    if (group.settled) {
        group = {};
    }
    group.origins[origin] += count;
    group.people += count;
}

__declspec(naked) void distribute_thunk() {
    __asm {
        SE_SAVE_ALL
        mov eax, [esp + SE_SAVED_ALL_BYTES + 4]
        mov edx, [esp + SE_SAVED_ALL_BYTES + 8]
        push 0
        push edx
        push eax
        push ecx
        call on_distribute
        SE_RESTORE_ALL
        jmp g_distribute
    }
}

__declspec(naked) void colonial_distribute_thunk() {
    __asm {
        SE_SAVE_ALL
        mov eax, [esp + SE_SAVED_ALL_BYTES + 4]
        mov edx, [esp + SE_SAVED_ALL_BYTES + 8]
        push 1
        push edx
        push eax
        push ecx
        call on_distribute
        SE_RESTORE_ALL
        jmp g_distribute
    }
}

__declspec(naked) void add_colonial_thunk() {
    __asm {
        SE_SAVE_ALL
        mov eax, [esp + SE_SAVED_ALL_BYTES + 4]
        mov edx, [esp + SE_SAVED_ALL_BYTES + 8]
        mov ecx, [esp + SE_SAVED_ALL_BYTES + 12]
        push ecx
        push edx
        push eax
        call on_add_colonial
        SE_RESTORE_ALL
        jmp g_add_colonial
    }
}

// The largest transfers of the last month that a choice still in force explains.
std::vector<Pair> largest_transfers() {
    int country = game::player_index();
    int day = today();
    std::map<Pair, int64_t> people;
    for (auto it = transfers().begin(); it != transfers().end();) {
        if (day - it->second.day > kDaysShown) {
            it = transfers().erase(it);
            continue;
        }
        int from = std::get<0>(it->first);
        int to = std::get<1>(it->first);
        uintptr_t origin = game::province(static_cast<uint32_t>(from));
        uintptr_t destination = game::province(static_cast<uint32_t>(to));
        if (guides(country, origin, destination, it->second.group)) {
            people[{from, to}] += it->second.people;
        }
        ++it;
    }
    std::vector<std::pair<Pair, int64_t>> sorted(people.begin(), people.end());
    std::stable_sort(sorted.begin(), sorted.end(),
                     [](const auto& a, const auto& b) { return a.second > b.second; });
    std::vector<Pair> out;
    for (size_t i = 0; i < std::min(sorted.size(), kMaxArrows); ++i) {
        out.push_back(sorted[i].first);
    }
    std::sort(out.begin(), out.end()); // the same arrows in another order are the same
    return out;
}

bool arrow_type_exists(uintptr_t idler, const char* name) {
    using PtrMethod = uintptr_t(__fastcall*)(uintptr_t, void*);
    uintptr_t types = game::vt<PtrMethod>(idler, kIdlerRenderer)(idler, nullptr) + kRendererArrowTypes;
    std::string text(name);
    GameString key(text);
    const GameString* key_at = &key;
    uintptr_t find = hooks::exe_va(kFindObjectType);
    uintptr_t found = 0;
    __asm {
        push key_at
        mov eax, types
        call find
        mov found, eax
    }
    return found != 0;
}

const char* arrow_type(uintptr_t idler) {
    static const char* const type = [idler]() -> const char* {
        for (const char* name : {kArrowType, kVanillaArrowType}) {
            if (arrow_type_exists(idler, name)) {
                logf("direct_immigration: arrows of type %s", name);
                return name;
            }
        }
        logf("direct_immigration: no arrow type, no arrows");
        return nullptr;
    }();
    return type;
}

// A straight arrow: AddArrow puts the origin before the path.
void add_arrow(uintptr_t map_view, const Pair& pair, const char* type) {
    PathNode node{pair.second, nullptr, nullptr, 0};
    Path path{&node, &node, 1, 0};
    using AddFn = void(__fastcall*)(uintptr_t, void*, uintptr_t, const Path*, GameString);
    game::fn<AddFn>(kAddArrow)(game::province(static_cast<uint32_t>(pair.first)), nullptr, map_view, &path,
                               GameString(std::string(type))); // under 16 characters: held in the object
}

void __stdcall show_arrows(uintptr_t idler) {
    Drawn& d = drawn();
    int period = today() / kDaysPerUpdate;
    if (g_installed && (d.version != version() || d.period != period)) {
        d.version = version();
        d.period = period;
        d.wanted = largest_transfers();
    }
    if (d.wanted.empty() && d.pairs.empty()) {
        return;
    }
    using PtrMethod = uintptr_t(__fastcall*)(uintptr_t, void*);
    uintptr_t map_view = game::vt<PtrMethod>(idler, kIdlerMapView)(idler, nullptr);
    if (!map_view) {
        return;
    }
    game::Range live = game::vector_at(map_view + kMapViewArrows);
    bool ours = !d.arrows.empty() && std::equal(live.begin, live.end, d.arrows.begin(), d.arrows.end());
    if (!ours) { // a map mode deleted them
        d.arrows.clear();
        d.pairs.clear();
    }
    if (d.wanted == d.pairs) {
        return;
    }
    if (ours) {
        game::fn<void(__stdcall*)(uintptr_t)>(kClearArrows)(map_view);
        d.arrows.clear();
        d.pairs.clear();
    } else if (live.size() != 0) {
        return; // the map mode's own arrows
    }
    const char* type = d.wanted.empty() ? nullptr : arrow_type(idler);
    if (!type) {
        return;
    }
    for (const Pair& pair : d.wanted) {
        add_arrow(map_view, pair, type);
    }
    live = game::vector_at(map_view + kMapViewArrows);
    d.arrows.assign(live.begin, live.end);
    d.pairs = d.wanted;
}

__declspec(naked) void map_dirty_thunk() {
    __asm {
        call g_prev_map_dirty
        SE_SAVE_ALL
        push esi
        call show_arrows
        SE_RESTORE_ALL
        ret
    }
}

} // namespace

void forget_transfers() {
    transfers().clear();
    colonial_groups().clear();
    drawn().wanted.clear();
    drawn().period = 0;
}

bool install_arrows() {
    g_distribute = hooks::exe_va(kDistribute);
    g_add_colonial = hooks::exe_va(kAddColonial);
    struct Site {
        uint32_t call;
        uintptr_t original;
        void (*thunk)();
    };
    const Site sites[] = {
        {kDistributeCalls[0], g_distribute, distribute_thunk},
        {kDistributeCalls[1], g_distribute, distribute_thunk},
        {kColonialDistributeCalls[0], g_distribute, colonial_distribute_thunk},
        {kColonialDistributeCalls[1], g_distribute, colonial_distribute_thunk},
        {kAddColonialCall, g_add_colonial, add_colonial_thunk},
    };
    for (const Site& site : sites) {
        if (hooks::call_target(hooks::exe_va(site.call)) != site.original) {
            log_off("direct_immigration: site %08X not recognised, no arrows", site.call);
            return false;
        }
    }
    for (const Site& site : sites) {
        if (!hooks::redirect_call(hooks::exe_va(site.call), site.original,
                                  reinterpret_cast<uintptr_t>(site.thunk))) {
            log_off("direct_immigration: site %08X could not be hooked, no arrows", site.call);
            return false;
        }
    }
    g_installed = hooks::chain_call_logged("direct_immigration", kMapDirtyCall, kMapDirty,
                                           reinterpret_cast<uintptr_t>(&map_dirty_thunk), g_prev_map_dirty);
    return g_installed;
}

} // namespace se::features::immigration
