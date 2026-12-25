#include "features/stability/migrant_culture.h"

#include <cstdint>

#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04, Province_MergeArrivals (0x004BA780, called by DayTick once a day per province): each group of
// migrants that arrived joins the first pop of the province that fits, looked for in three passes:
//
//   1. the same type, culture and religion           2. the same strata and culture
//   3. the same type and culture group, 0x004BA9C2..0x004BA9FD
//
// and becomes a new pop (0x004BAA33) when none does. Joining only adds to the size of the pop found, so the
// third pass turns the migrants into another culture. Its last test, with ECX = the culture of the pop and
// EDX = the culture of the migrants:
//
//   0x004BA9F7  MOV ECX,[ECX+0x50]         the culture group
//   0x004BA9FA  CMP ECX,[EDX+0x50]
//   0x004BA9FD  JNE 0x004BA9C2             the next pop
//
// becomes a comparison of the cultures themselves. A pop of the same type and culture was already taken by the
// second pass, which asks for less, so the third now finds nothing. ECX is not read after the JNE.
//
// Changes results: every machine of a multiplayer game needs the same value (build_checksum covers it).

namespace cp::features {

namespace {

constexpr uint32_t kSiteRva = 0xBA9F7;
constexpr unsigned char kSiteBytes[] = {0x8B, 0x49, 0x50, 0x3B, 0x4A, 0x50};
constexpr unsigned char kSameCulture[] = {0x3B, 0xCA, 0x0F, 0x1F, 0x40, 0x00}; // CMP ECX,EDX; NOP

} // namespace

void install_migrant_culture(const Config& config) {
    if (!config.fix_migrant_culture) {
        logf("fix_migrant_culture: disabled");
        return;
    }
    uintptr_t site = hooks::exe_addr(kSiteRva);
    if (!hooks::expect_bytes(site, kSiteBytes, sizeof(kSiteBytes)) ||
        !hooks::write_bytes(site, kSameCulture, sizeof(kSameCulture))) {
        log_off("fix_migrant_culture: site %08X not recognised, off", hooks::listing_va(kSiteRva));
        return;
    }
    logf("fix_migrant_culture: active, migrants without a pop of their culture at the destination form one");
}

} // namespace cp::features
