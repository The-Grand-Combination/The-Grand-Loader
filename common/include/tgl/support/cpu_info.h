#pragma once

#include <cstdint>
#include <string>

namespace tgl {

// What this machine's processor is, as Windows and CPUID report it. Speed and logs only: it differs between
// players, so nothing the simulation computes may depend on it.
struct CpuInfo {
    std::string name;       // CPUID brand string, or "unknown processor"
    int cores = 0;          // physical cores, at least 1
    int logical = 0;        // hardware threads, at least `cores`
    uint32_t l3_bytes = 0;  // the largest L3 one core can use, 0 when not reported
    int l3_count = 0;       // L3 caches in the machine (core complexes on AMD)
};

CpuInfo read_cpu_info();

}  // namespace tgl
