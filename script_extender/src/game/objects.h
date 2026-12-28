#pragma once

#include <cstdint>
#include <cstring>
#include <string>

#include "tgl/support/game_string.h"

#include "game/offsets.h"
#include "hooks/memory.h"

// Reading game objects. Layouts and addresses: docs/re/symbols (structs.csv, globals.csv).

namespace se::game {

using tgl::GameString;

constexpr uint32_t kWorld = 0x012588E8;           // g_world
constexpr uint32_t kBuildingDb = 0x0125CE80;      // g_buildingDb

// World
// g_buildingDb, CBuilding
constexpr uint32_t kDbProvinceBuildings = 0x1C;  // vector<CBuilding*>, indexed by CBuilding+0x134

template <class T>
T read(uintptr_t at) {
    return *reinterpret_cast<const T*>(at);
}

// A function of the exe at listing VA `va`, and a virtual method of a game object (`slot` in bytes).
template <class T>
T fn(uint32_t va) {
    return reinterpret_cast<T>(hooks::exe_va(va));
}

template <class T>
T vt(uintptr_t object, uint32_t slot) {
    return read<T>(read<uintptr_t>(object) + slot);
}

// A game vector of pointers (begin, end).
struct Range {
    uintptr_t* begin;
    uintptr_t* end;
    size_t size() const { return static_cast<size_t>(end - begin); }
};

inline Range vector_at(uintptr_t at) { return {read<uintptr_t*>(at), read<uintptr_t*>(at + 4)}; }

inline uintptr_t world() { return read<uintptr_t>(hooks::exe_va(kWorld)); }

// The local player's country index. Differs between machines: display and orders only, never the simulation.
inline int player_index() { return read<int>(world() + kWorldPlayerIndex); }

// Whether the running game has more than one player.
inline bool multiplayer() {
    int players = 0;
    for (uintptr_t p = world() ? read<uintptr_t>(world() + kWorldPlayers) : 0; p; p = read<uintptr_t>(p + 0x3C)) {
        players += read<int>(p + 0x1C) != -1;
    }
    return players > 1;
}

// The countries' indices are 1 to country_count() - 1; 0 before the game data is loaded.
inline int country_count() {
    uintptr_t manager = read<uintptr_t>(hooks::exe_va(kCountryManager));
    return manager ? read<int>(manager) : 0;
}

inline uintptr_t country(int index) {
    uintptr_t countries = read<uintptr_t>(read<uintptr_t>(hooks::exe_va(kCountryManager)) + 4);
    return read<uintptr_t>(countries + static_cast<uint32_t>(index) * 4);
}

inline uintptr_t province(uint32_t id) {
    return read<uintptr_t>(read<uintptr_t>(world() + kWorldProvinces) + id * 4);
}

// The province buildings of buildings.txt in file order (empty before the game data is loaded).
inline Range province_buildings() {
    uintptr_t db = read<uintptr_t>(hooks::exe_va(kBuildingDb));
    return db ? vector_at(db + kDbProvinceBuildings) : Range{nullptr, nullptr};
}

inline std::string building_name(uintptr_t building) { return GameString::copy(building + kBuildingName); }

}  // namespace se::game
