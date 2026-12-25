#include "game/buildings.h"

#include "game/command.h"
#include "game/objects.h"
#include "game/script.h"
#include "hooks/memory.h"

namespace se::game {

namespace {

// Province_CanExpandBuilding: EDI = country, (bld, prov), RET 8
constexpr uint32_t kCanExpand = 0x00511E70;
// Building_ComputeExpandCost: EDX = prov, ESI = i64 out, (bld, country, stockpile)
constexpr uint32_t kExpandCost = 0x004DA790;
// ConstructBuildingCommand_ctor: stdcall (this, bld, provId, tag, countryIdx), RET 0x14
constexpr uint32_t kConstructCommandCtor = 0x0057B560;
constexpr uint32_t kConstructCommandSize = 0x58;

}  // namespace

bool can_expand(uintptr_t country, uintptr_t building, uintptr_t province) {
    uintptr_t fn = hooks::exe_va(kCanExpand);
    unsigned char result;
    __asm {
        push edi
        mov edi, country
        push province
        push building
        call fn
        pop edi
        mov result, al
    }
    return result != 0;
}

int64_t expand_cost(uintptr_t country, uintptr_t building, uintptr_t province) {
    uintptr_t fn = hooks::exe_va(kExpandCost);
    uintptr_t stockpile = country + kCountryStockpile;
    int64_t cost = 0;
    int64_t* cost_out = &cost;
    __asm {
        push esi
        mov esi, cost_out
        mov edx, province
        push stockpile
        push country
        push building
        call fn
        pop esi
    }
    return cost;
}

void post_construction(uintptr_t building, uintptr_t province, uint32_t tag, int index) {
    // The session first: a command is only built when there is somewhere to queue it (none outside a
    // running game means nothing to post).
    uintptr_t session = command_session();
    if (!session) {
        return;
    }
    void* memory = game_new(kConstructCommandSize);
    if (!memory) {
        return;
    }
    using Ctor = uintptr_t(__stdcall*)(void*, uintptr_t, uint32_t, uint32_t, int);
    uintptr_t command = reinterpret_cast<Ctor>(hooks::exe_va(kConstructCommandCtor))(
        memory, building, read<uint32_t>(province + kProvinceId), tag, index);
    post_command(session, command);
}

}  // namespace se::game
