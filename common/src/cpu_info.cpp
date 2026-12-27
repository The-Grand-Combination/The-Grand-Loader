#include "tgl/support/cpu_info.h"

#include <windows.h>
#include <intrin.h>

#include <algorithm>
#include <cstring>
#include <vector>

namespace tgl {

namespace {

std::string brand_string() {
    int regs[4];
    __cpuid(regs, static_cast<int>(0x80000000));
    if (static_cast<unsigned>(regs[0]) < 0x80000004u) {
        return "unknown processor";
    }
    char text[49] = {};
    for (int i = 0; i < 3; i++) {
        __cpuid(regs, static_cast<int>(0x80000002u + i));
        std::memcpy(text + i * 16, regs, sizeof(regs));
    }
    std::string name = text;  // padded with spaces on either side
    size_t first = name.find_first_not_of(' ');
    if (first == std::string::npos) {
        return "unknown processor";
    }
    return name.substr(first, name.find_last_not_of(' ') - first + 1);
}

}  // namespace

CpuInfo read_cpu_info() {
    CpuInfo info;
    info.name = brand_string();

    DWORD size = 0;
    GetLogicalProcessorInformation(nullptr, &size);
    std::vector<SYSTEM_LOGICAL_PROCESSOR_INFORMATION> entries(size / sizeof(SYSTEM_LOGICAL_PROCESSOR_INFORMATION));
    if (!entries.empty() && GetLogicalProcessorInformation(entries.data(), &size)) {
        for (const auto& entry : entries) {
            if (entry.Relationship == RelationProcessorCore) {
                info.cores++;
            } else if (entry.Relationship == RelationCache && entry.Cache.Level == 3) {
                info.l3_count++;
                info.l3_bytes = std::max<uint32_t>(info.l3_bytes, entry.Cache.Size);
            }
        }
    }
    SYSTEM_INFO system;
    GetSystemInfo(&system);
    info.logical = std::max(1, static_cast<int>(system.dwNumberOfProcessors));
    if (info.cores < 1 || info.cores > info.logical) {
        info.cores = info.logical;
    }
    return info;
}

}  // namespace tgl
