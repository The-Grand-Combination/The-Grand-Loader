#pragma once

#include <cstdint>

#include "game/world.h"

// Armies, their brigades and the AI objects that hold them (docs/re/systems/ai-military.md).

namespace cp::game {

// Every list of the unit code: {first, last, count}, node {object, previous, next}.
constexpr uint32_t kNodeObject = 0;
constexpr uint32_t kNodeNext = 8;

constexpr uint32_t kCountryUnits = 0x7B4; // list of CUnit*: armies and fleets

// CUnit
constexpr uint32_t kUnitIsArmySlot = 0x38;   // vtable slot: bool thiscall()
constexpr uint32_t kUnitPlannedList = 0x90;  // the AI's list of its brigades or ships while its jobs run
constexpr uint32_t kUnitPlannedCount = 0x98; // their number

// CSubUnit and its definition (units/*.txt)
constexpr uint32_t kSubUnitDefinition = 0x38;
constexpr uint32_t kDefinitionMaxStrength = 0xB0; // max_strength x1000: men of a full brigade

// AI objects
constexpr uint32_t kAiArmyUnits = 0xAC; // CAIArmy: list of the armies it commands

inline bool is_army(uintptr_t unit) {
    using IsArmyFn = bool(__thiscall*)(uintptr_t);
    return reinterpret_cast<IsArmyFn>(read32(read32(unit) + kUnitIsArmySlot))(unit);
}

} // namespace cp::game
