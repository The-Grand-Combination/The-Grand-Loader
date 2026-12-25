#pragma once

#include <cstdint>

// New script triggers: docs/re/systems/triggers.md ("Recipe: a new trigger"). One hook on the trigger factory
// (TriggerBlock_AddChild 0x008B33E0) serves every feature: each adds a builder for its own tokens.

namespace se::game {

// Vtable slots shared by the simple trigger classes (13 slots; the RTTI locator at [-1]).
constexpr uint32_t kTriggerSlots = 13;
constexpr uint32_t kTriggerSlotEvaluate = 6; // bool thiscall (CEventScope*), RET 4
// thiscall (std::string* out, scope, bool negated, int depth), RET 0x10; returns out
constexpr uint32_t kTriggerSlotTooltip = 10;

// A builder gets every token the factory sees; for one of its own it builds the trigger (usually with
// build_trigger_template) and returns true with the factory's return value in `result`.
using TriggerBuilder = bool (*)(uintptr_t block, uintptr_t parser, int token, uintptr_t& result);

// Hooks the factory on first use; false when its entry is not the expected one.
bool add_trigger_builder(TriggerBuilder builder);

// Builds the vanilla trigger `template_token` in `block` (the factory allocates, appends and parses it)
// and returns it when it has the vtable `template_vtable` (resolved), else 0. `result` = the factory's
// return value.
uintptr_t build_trigger_template(uintptr_t block, uintptr_t parser, int template_token,
                                 uintptr_t template_vtable, uintptr_t& result);

// A copy of the trigger vtable at `base` (resolved) in `storage` (kTriggerSlots + 1 entries: [0] = the RTTI
// locator), with Evaluate and the tooltip replaced; returns the address to store in the trigger.
uintptr_t copy_trigger_vtable(uintptr_t base, uintptr_t* storage, uintptr_t evaluate, uintptr_t tooltip);

} // namespace se::game
