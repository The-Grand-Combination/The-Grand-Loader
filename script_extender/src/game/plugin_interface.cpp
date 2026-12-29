#include "game/plugin_interface.h"

#include <windows.h>

#include <algorithm>

#include "game/objects.h"
#include "game/script.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// The game's per-file sequence: FileReader, ParserBlock, (target+4)->vt[0xC]. The plugin's interface/*.gfx
// are read at the end of the game's .gfx loop (0x00635D89), so the sprites get the same later setup as the
// game's: parsed after it, a sprite has no texture at +0xD0 and drawing it crashes.
// docs/re/systems/diplomacy.md.

namespace se::game {

namespace {

constexpr uint32_t kGfxLoopEnd = 0x00635D89; // after the last .gfx: MOV EDX,[EBP-0x40]; MOV ECX,[EDX+0x128]
constexpr uint8_t kGfxLoopEndBytes[] = {0x8B, 0x55, 0xC0, 0x8B, 0x8A, 0x28, 0x01, 0x00, 0x00};
constexpr uint32_t kAppGfx = 0x11C;
constexpr uint32_t kReadBlock = 0x0C; // (target+4)->vt[0xC](block)

uintptr_t g_gfx_back = 0; // kGfxLoopEnd + 9
bool g_hooked = false;

void __stdcall load_gfx(uintptr_t app) {
    std::string dir = plugin_physfs_dir() + "/interface/";
    if (uintptr_t gfx = read<uintptr_t>(app + kAppGfx)) {
        for (const std::string& name : plugin_interface_files(L"*.gfx")) {
            parse_interface_file(gfx, dir + name);
        }
    }
}

// Jumped to from kGfxLoopEnd (EBP = EU3App_LoadResources' frame, [EBP-0x40] = the application).
__declspec(naked) void gfx_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [ebp - 0x40]
        call load_gfx
        SE_RESTORE_ALL
        mov edx, [ebp - 0x40]
        mov ecx, [edx + 0x128]
        jmp g_gfx_back
    }
}

} // namespace

std::string plugin_physfs_dir() {
    std::string relative = game_relative(host().plugin_dir);
    return relative.empty() ? "mod/script_extender" : relative;
}

std::vector<std::string> plugin_interface_files(const wchar_t* pattern) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW data;
    HANDLE h = FindFirstFileW((std::wstring(host().plugin_dir) + L"\\interface\\" + pattern).c_str(), &data);
    if (h == INVALID_HANDLE_VALUE) {
        return out;
    }
    do {
        std::string name;
        for (const wchar_t* c = data.cFileName; *c; ++c) {
            name += static_cast<char>(*c);
        }
        out.push_back(name);
    } while (FindNextFileW(h, &data));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

void parse_interface_file(uintptr_t target, const std::string& path) {
    uintptr_t block = parser_block(path);
    if (!block) {
        return;
    }
    uintptr_t reader_iface = target + 4;
    using ReadFn = void(__fastcall*)(uintptr_t, void*, uintptr_t);
    vt<ReadFn>(reader_iface, kReadBlock)(reader_iface, nullptr, block);
    using DeleteFn = void(__fastcall*)(uintptr_t, void*, int);
    vt<DeleteFn>(block, 0)(block, nullptr, 1);
    logf("interface: loaded %s", path.c_str());
}

bool load_plugin_gfx() {
    if (!g_hooked) {
        g_gfx_back = hooks::exe_va(kGfxLoopEnd) + sizeof(kGfxLoopEndBytes);
        g_hooked = hooks::jump_hook(hooks::exe_va(kGfxLoopEnd), kGfxLoopEndBytes, sizeof(kGfxLoopEndBytes),
                                    reinterpret_cast<uintptr_t>(&gfx_thunk));
        if (!g_hooked) {
            logf("interface: the end of the .gfx loop at %08X is not the expected one", kGfxLoopEnd);
        }
    }
    return g_hooked;
}

} // namespace se::game
