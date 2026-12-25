#pragma once

#include <cstddef>
#include <cstdint>
#include <span>

#include "hooks/memory.h"
#include "log.h"

// The simulation's sites are hooked all or none: a machine with half of them would leave the others' game. So
// each file has a *_recognised(), which changes nothing, and a hook_*(), for when every one is.

namespace se::features::immigration {

// Instructions replaced by a JMP to `thunk`, which does their work and continues at `*back`.
struct JumpSite {
    uint32_t va;
    std::span<const unsigned char> bytes;
    void (*thunk)();
    uintptr_t* back;
};

inline bool recognised(std::span<const JumpSite> sites) {
    for (const JumpSite& site : sites) {
        if (!hooks::expect_bytes(hooks::exe_va(site.va), site.bytes.data(), site.bytes.size())) {
            log_off("direct_immigration: site %08X not recognised, off", site.va);
            return false;
        }
    }
    return true;
}

inline bool hook(std::span<const JumpSite> sites) {
    bool ok = true;
    for (const JumpSite& site : sites) {
        *site.back = hooks::exe_va(site.va) + site.bytes.size();
        ok = hooks::jump_hook(hooks::exe_va(site.va), site.bytes.data(), site.bytes.size(),
                              reinterpret_cast<uintptr_t>(site.thunk)) &&
             ok;
    }
    return ok;
}

} // namespace se::features::immigration
