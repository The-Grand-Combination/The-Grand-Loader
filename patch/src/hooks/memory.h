#pragma once

#include "tgl/support/memory.h"

// The shared primitives; this plugin's sources store RVAs and resolve them with exe_addr.
namespace cp::hooks {

using namespace tgl::hooks;

// tgl::hooks::chain_call_logged for exe RVAs.
inline bool chain_call_logged(const char* feature, uint32_t site_rva, uint32_t expected_rva, uintptr_t target,
                              uintptr_t& previous) {
    return tgl::hooks::chain_call_logged(feature, listing_va(site_rva), listing_va(expected_rva), target,
                                         previous);
}

}  // namespace cp::hooks
