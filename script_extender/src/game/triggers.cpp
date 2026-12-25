#include "game/triggers.h"

#include "game/objects.h"
#include "hooks/memory.h"
#include "log.h"

namespace se::game {

namespace {

// TriggerBlock_AddChild: trigger slot 4, thiscall (block, parser, token), RET 8
constexpr uint32_t kTriggerFactory = 0x008B33E0;
constexpr uint8_t kTriggerFactoryEntry[] = {0x55, 0x8B, 0xEC, 0x83, 0xE4, 0xF8};
constexpr uint32_t kTriggerBlockEnd = 0x0C; // vector<CTrigger*> {begin +0x08, end +0x0C, capacity}
constexpr size_t kMaxBuilders = 8;

using FactoryFn = uintptr_t(__fastcall*)(uintptr_t, void*, uintptr_t, int);

uintptr_t g_trampoline = 0;
bool g_failed = false;
TriggerBuilder g_builders[kMaxBuilders];
size_t g_builder_count = 0;

uintptr_t __fastcall factory(uintptr_t block, void*, uintptr_t parser, int token) {
    uintptr_t result = 0;
    for (size_t i = 0; i < g_builder_count; ++i) {
        if (g_builders[i](block, parser, token, result)) {
            return result;
        }
    }
    return reinterpret_cast<FactoryFn>(g_trampoline)(block, nullptr, parser, token);
}

} // namespace

bool add_trigger_builder(TriggerBuilder builder) {
    if (g_failed || g_builder_count == kMaxBuilders) {
        return false;
    }
    if (!g_trampoline) {
        uintptr_t site = hooks::exe_va(kTriggerFactory);
        uintptr_t trampoline = 0;
        if (!hooks::expect_bytes(site, kTriggerFactoryEntry, sizeof(kTriggerFactoryEntry)) ||
            !(trampoline = hooks::make_trampoline(site, sizeof(kTriggerFactoryEntry)))) {
            g_failed = true;
            logf("triggers: the trigger factory at %08X is not the expected one; no new triggers",
                 kTriggerFactory);
            return false;
        }
        g_trampoline = trampoline; // before the jump: the factory may run on another thread at once
        if (!hooks::jump_hook(site, kTriggerFactoryEntry, sizeof(kTriggerFactoryEntry),
                              reinterpret_cast<uintptr_t>(&factory))) {
            g_failed = true;
            logf("triggers: the trigger factory at %08X could not be hooked; no new triggers",
                 kTriggerFactory);
            return false;
        }
    }
    g_builders[g_builder_count++] = builder;
    return true;
}

uintptr_t build_trigger_template(uintptr_t block, uintptr_t parser, int template_token,
                                 uintptr_t template_vtable, uintptr_t& result) {
    uintptr_t end_before = read<uintptr_t>(block + kTriggerBlockEnd);
    result = reinterpret_cast<FactoryFn>(g_trampoline)(block, nullptr, parser, template_token);
    uintptr_t end = read<uintptr_t>(block + kTriggerBlockEnd);
    uintptr_t trigger = end && end != end_before ? read<uintptr_t>(end - 4) : 0;
    return trigger && read<uintptr_t>(trigger) == template_vtable ? trigger : 0;
}

uintptr_t copy_trigger_vtable(uintptr_t base, uintptr_t* storage, uintptr_t evaluate, uintptr_t tooltip) {
    storage[0] = read<uintptr_t>(base - 4);
    for (uint32_t i = 0; i < kTriggerSlots; ++i) {
        storage[i + 1] = read<uintptr_t>(base + i * 4);
    }
    storage[kTriggerSlotEvaluate + 1] = evaluate;
    storage[kTriggerSlotTooltip + 1] = tooltip;
    return reinterpret_cast<uintptr_t>(&storage[1]);
}

} // namespace se::game
