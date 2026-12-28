#include "features/multiplayer/fpu_pin.h"

#include <cstdint>

#include "hooks/fpu.h"
#include "hooks/hourly_tick.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The game creates its Direct3D 9 device without D3DCREATE_FPU_PRESERVE (docs/re/systems/multiplayer.md),
// so on Windows the game thread runs with 24-bit x87 precision afterwards, while a thread that never
// created a device (and a game under a D3D9 translation layer such as dxvk) keeps the C runtime's
// 53-bit setting. The statically linked CRT also chooses between its SSE2 and x87 implementations of
// pow/exp/log/floor on every call by looking at MXCSR (must be the default 0x1F80) and the x87
// exception masks (must all be set): a patch that enables flush-to-zero, or a stray unmasked
// exception, silently switches those functions to the other implementation, with different last bits.
//
// This feature writes both registers at the start of every hourly tick, before the day is simulated, and at
// the start of Game_FinalizeLoadAndEnterGameplay (0x00662010, reached only through CInGameIdler's vtable, slot
// at 0x00E0A358), which computes the whole economy and runs DayTick twice before the first tick:
// precision from the ini (24 or 53 bits), rounding to nearest, all exceptions masked, MXCSR default.

namespace cp::features {

namespace {

uint16_t g_precision = hooks::kX87Precision24;
bool g_logged = false;

constexpr uint32_t kFinalizeSlotRva = 0xA0A358;
constexpr uint32_t kFinalizeRva = 0x262010;
uintptr_t g_finalize = 0;

void pin() {
    uint16_t cw;
    uint32_t csr;
    hooks::read_fpu(cw, csr);
    constexpr uint16_t kReplaced = hooks::kX87PrecisionMask | hooks::kX87RoundingMask;
    auto wanted = static_cast<uint16_t>((cw & ~kReplaced) | g_precision | hooks::kX87ExceptionMasks);
    if (!g_logged) {
        g_logged = true;
        logf("pin_fpu: first use: x87 control word %04X -> %04X, MXCSR %08X -> %08X", cw, wanted, csr,
             hooks::kMxcsrDefault);
    }
    if (cw != wanted || csr != hooks::kMxcsrDefault) {
        __asm fnclex
        hooks::write_fpu(wanted, hooks::kMxcsrDefault);
    }
}

// In the vtable slot: every register as the caller left it, then the original.
__declspec(naked) void finalize_thunk() {
    CP_SAVE_ALL
    __asm call pin
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_finalize]
}

}  // namespace

void install_fpu_pin(const Config& config) {
    if (!config.pin_fpu) {
        logf("pin_fpu: disabled");
        return;
    }
    g_precision = config.fpu_precision == 53 ? hooks::kX87Precision53 : hooks::kX87Precision24;
    if (!hooks::on_hourly_tick(&pin)) {
        log_off("pin_fpu: hourly tick hook unavailable, off");
        return;
    }
    g_finalize = hooks::exe_addr(kFinalizeRva);
    if (!hooks::replace_pointer(hooks::exe_addr(kFinalizeSlotRva), g_finalize,
                                reinterpret_cast<uintptr_t>(&finalize_thunk))) {
        logf("pin_fpu: slot %08X not recognised, a load runs with the registers as they are",
             hooks::listing_va(kFinalizeSlotRva));
    }
    logf("pin_fpu: active, %d-bit x87 precision, round to nearest, MXCSR default, set at every load and tick",
         g_precision == hooks::kX87Precision53 ? 53 : 24);
}

}  // namespace cp::features
