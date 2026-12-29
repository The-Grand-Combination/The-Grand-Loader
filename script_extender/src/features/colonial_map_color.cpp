#include "features/colonial_map_color.h"

#include <cstdint>

#include "game/objects.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Political colours: docs/re/systems/map-modes.md ("Political colours"), colonial levels: colonisation.md.
//
// - The owner's CALL Country_GetMapColor in MapColor_Political (0x007FCAD7) and MapColor_PoliticalPlain
//   (0x007FCC36) goes through a thunk; EDI = the province there. After the call (vassal_map_color's, when
//   that is on: this feature is installed after it), a province of colonial level 1, 2 or 3 gets colour *
//   share + white * (1 - share). White is what the political map paints land without an owner. The
//   controller's colour, the stripes of an occupation, stays.
// - The two commands that change a level in game redraw nothing by themselves, so before the CALL that
//   follows the change in CCreateColonyCommand_Execute (0x00585665) and at the CALL State_MakeFull of
//   CCreateStateCommand_Execute (0x00585040), the political mode is marked dirty:
//   CInGameIdler_ProcessMapDirty recolours it on the next frame when it is the one shown.
//
// Display only.

namespace se::features {

namespace {

using game::read;

constexpr uint32_t kGetMapColor = 0x004FB5C0; // ESI = country, EAX = out CColor; returns EAX, plain RET
constexpr uint32_t kOwnerColorCalls[] = {0x007FCAD7, 0x007FCC36};
constexpr uint32_t kColonyDoneCall = 0x00585665; // CALL Country_UpdateColonialPoints
constexpr uint32_t kUpdateColonialPoints = 0x00545BE0;
constexpr uint32_t kMakeFullCall = 0x00585040;
constexpr uint32_t kStateMakeFull = 0x004D1FA0;

// CColor: vtable, ?, floats r g b a, u8 "white"
constexpr uint32_t kColorRed = 0x08;
constexpr uint32_t kColorWhite = 0x18;
constexpr float kWhiteAbove = 0.999f; // as CColor_Scale

constexpr uint32_t kIdlerDirtyModes = 0x24; // int*: a flag per map mode
constexpr int kPoliticalMode = 1;

uintptr_t g_get_color[2] = {}; // what each CALL reached before
uintptr_t g_update_points = 0;
uintptr_t g_make_full = 0;
float g_share[4] = {1.0f, 1.0f, 1.0f, 1.0f}; // by level

void __stdcall fade(uintptr_t province, uint8_t* color) {
    int level = read<int>(province + game::kProvinceColonialLevel);
    if (level <= 0 || level > game::kLevelClaimed) {
        return;
    }
    float share = g_share[level];
    auto* rgb = reinterpret_cast<float*>(color + kColorRed);
    bool white = true;
    for (int i = 0; i < 3; ++i) {
        rgb[i] = rgb[i] * share + (1.0f - share);
        white = white && rgb[i] > kWhiteAbove;
    }
    color[kColorWhite] = white ? 1 : 0;
}

void __cdecl redraw() {
    uintptr_t idler = game::world() ? read<uintptr_t>(game::world() + game::kWorldIdler) : 0;
    if (int* dirty = idler ? read<int*>(idler + kIdlerDirtyModes) : nullptr) {
        dirty[kPoliticalMode] = 1;
    }
}

// MapColor_Political keeps its dim factor in XMM1 across the call.
#define SE_COLOR_THUNK(name, index)                       \
    __declspec(naked) void name() {                       \
        __asm call dword ptr [g_get_color + index * 4]    \
        SE_SAVE_ALL                                       \
        __asm push eax                                    \
        __asm push edi                                    \
        __asm call fade                                   \
        SE_RESTORE_ALL                                    \
        __asm ret                                         \
    }

SE_COLOR_THUNK(political_thunk, 0)
SE_COLOR_THUNK(plain_thunk, 1)

// The arguments of the replaced CALLs stay as they are.
#define SE_REDRAW_THUNK(name, target) \
    __declspec(naked) void name() {   \
        SE_SAVE_ALL                   \
        __asm call redraw             \
        SE_RESTORE_ALL                \
        __asm jmp target              \
    }

SE_REDRAW_THUNK(colony_done_thunk, g_update_points)
SE_REDRAW_THUNK(make_full_thunk, g_make_full)

} // namespace

void install_colonial_map_color(const Config& config) {
    if (!config.colonial_map_color) {
        logf("colonial_map_color: disabled");
        return;
    }
    g_share[game::kLevelColony] = static_cast<float>(config.colonial_map_color_colony) / 100.0f;
    g_share[game::kLevelProtectorate] = static_cast<float>(config.colonial_map_color_protectorate) / 100.0f;
    g_share[game::kLevelClaimed] = static_cast<float>(config.colonial_map_color_claimed) / 100.0f;
    for (uint32_t site : kOwnerColorCalls) {
        if (!hooks::call_target(hooks::exe_va(site))) {
            log_off("colonial_map_color: site %08X not recognised, off", site);
            return;
        }
    }
    void (*const thunks[])() = {&political_thunk, &plain_thunk};
    for (int i = 0; i < 2; ++i) {
        // Set by chain_call before the first map is drawn: nothing runs this code while plugins load.
        hooks::chain_call(hooks::exe_va(kOwnerColorCalls[i]), reinterpret_cast<uintptr_t>(thunks[i]),
                          g_get_color[i]);
    }
    bool redraws = hooks::chain_call_logged("colonial_map_color", kColonyDoneCall, kUpdateColonialPoints,
                                            reinterpret_cast<uintptr_t>(&colony_done_thunk), g_update_points);
    redraws = hooks::chain_call_logged("colonial_map_color", kMakeFullCall, kStateMakeFull,
                                       reinterpret_cast<uintptr_t>(&make_full_thunk), g_make_full) && redraws;
    logf("colonial_map_color: active, colony %d%%, protectorate %d%%, claimed %d%% of the owner's colour%s",
         config.colonial_map_color_colony, config.colonial_map_color_protectorate,
         config.colonial_map_color_claimed, redraws ? "" : "; not redrawn at once after an upgrade");
}

} // namespace se::features
