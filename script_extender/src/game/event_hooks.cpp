#include "game/event_hooks.h"

#include <cstddef>

#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// - CEvent's vtable slot 4 (Event_OnToken, 0x008A6280) gets a wrapper that offers each key to the handlers
//   and gives the others to the original.
// - Both calls of EventWindow_ctor (Event_Fire and the console `event` command) go through a thunk that runs
//   the constructor between the `before` and the `after` handlers. The arguments stay where the caller pushed
//   them: the scope is a by-value object that points to itself, so it must not be copied.

namespace se::game {

namespace {

constexpr uint32_t kEventOnTokenSlot = 0x00E2C844; // CEvent_vftable slot 4
constexpr uint32_t kEventOnToken = 0x008A6280;     // thiscall (event; parser, key token), RET 8
constexpr uint32_t kWindowCtor = 0x008A8F30;       // stdcall (this, event, CEventScope by value), RET 0x50
constexpr uint32_t kWindowCtorCalls[] = {
    0x008A8476, // Event_Fire
    0x0041F54E, // Console_Event
};

// Plain arrays: filled at install, under the loader lock.
constexpr size_t kMaxHandlers = 4;
EventKeyHandler g_keys[kMaxHandlers] = {};
size_t g_key_count = 0;
EventWindowHandler g_windows[kMaxHandlers] = {};
size_t g_window_count = 0;

uintptr_t g_window_ctor = 0; // EventWindow_ctor, resolved; 0 until hooked
uintptr_t g_ctor_return = 0; // caller of the thunk; the constructor is not reentrant

using OnTokenFn = void(__fastcall*)(uintptr_t event, void*, uintptr_t parser, int token);

void __fastcall on_token(uintptr_t event, void*, uintptr_t parser, int token) {
    for (size_t i = 0; i < g_key_count; ++i) {
        if (g_keys[i](event, parser, token)) {
            return;
        }
    }
    reinterpret_cast<OnTokenFn>(hooks::exe_va(kEventOnToken))(event, nullptr, parser, token);
}

void __stdcall before_window(uintptr_t event) {
    for (size_t i = 0; i < g_window_count; ++i) {
        if (g_windows[i].before) {
            g_windows[i].before(event);
        }
    }
}

void __stdcall after_window(uintptr_t event_window) {
    for (size_t i = 0; i < g_window_count; ++i) {
        if (g_windows[i].after && event_window) {
            g_windows[i].after(event_window);
        }
    }
}

// Replaces CALL EventWindow_ctor, which pops its own arguments. After the POP: [ESP] = this, [ESP+4] = event.
__declspec(naked) void window_ctor_thunk() {
    __asm {
        pop g_ctor_return
        SE_SAVE_ALL
        push dword ptr [esp + SE_SAVED_ALL_BYTES + 4]
        call before_window
        SE_RESTORE_ALL
        call g_window_ctor
        SE_SAVE_ALL
        push eax
        call after_window
        SE_RESTORE_ALL
        push g_ctor_return
        ret
    }
}

} // namespace

bool add_event_key(EventKeyHandler handler) {
    if (g_key_count == kMaxHandlers) {
        return false;
    }
    if (g_key_count == 0 &&
        !hooks::replace_pointer(hooks::exe_va(kEventOnTokenSlot), hooks::exe_va(kEventOnToken),
                                reinterpret_cast<uintptr_t>(&on_token))) {
        logf("events: CEvent vtable slot at %08X is not the expected one", kEventOnTokenSlot);
        return false;
    }
    g_keys[g_key_count++] = handler;
    return true;
}

bool add_event_window(EventWindowHandler handler) {
    if (g_window_count == kMaxHandlers) {
        return false;
    }
    if (!g_window_ctor) {
        uintptr_t ctor = hooks::exe_va(kWindowCtor);
        for (uint32_t site : kWindowCtorCalls) {
            if (hooks::call_target(hooks::exe_va(site)) != ctor) {
                logf("events: the EventWindow_ctor call at %08X is not the expected one", site);
                return false;
            }
        }
        g_window_ctor = ctor; // before the thunk can run
        for (uint32_t site : kWindowCtorCalls) {
            hooks::redirect_call(hooks::exe_va(site), ctor, reinterpret_cast<uintptr_t>(&window_ctor_thunk));
        }
    }
    g_windows[g_window_count++] = handler;
    return true;
}

} // namespace se::game
