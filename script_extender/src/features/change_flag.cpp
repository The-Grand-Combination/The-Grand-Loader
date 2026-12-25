#include "features/change_flag.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <map>
#include <string>
#include <vector>

#include "game/choice_effect.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "game/physfs.h"
#include "game/script.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Flags: docs/re/systems/flags.md ("Drawing a flag", "Extra flags").
//
// - Every flag the game draws (shields, map, ledger, events, chat...) goes through Country_GetFlagTexture
//   (0x0052FC10: EAX = CCountry*, returns the index of a flag atlas in g_flagOwner+0x6BD6C, plain RET).
//   The caller then takes atlases[index] and the country's cell from the atlas's cell table (+0x14, by the
//   country's index +0x20) and cell size (1 / columns +0x38, 1 / rows +0x34).
// - Its entry (`56 8B F0 8B 8E D0 0B 00 00`: PUSH ESI; MOV ESI,EAX; MOV ECX,[ESI+0xBD0]) jumps to
//   flag_texture_thunk. For a country with an extra flag it returns the index of a one-cell atlas of the
//   plugin's: the file's texture (D3DX at its own size, as the single flags), one column and one row,
//   and a cell table whose every cell is at (0, 0), so any country's cell is the whole texture. Every other
//   country goes to the original. One atlas per file, appended to the game's atlas vector when first drawn.
// - The effect keeps the choice as the country flag `se_flag_<path, / as __>` (game/choice_effect.h); it is
//   read back per country when its flag is drawn, and again after a load.
// Display only: the effect changes nothing but a country flag, the same on every machine.

namespace se::features {

namespace {

using game::GameString;
using game::read;

constexpr const char* kFlagPrefix = "se_flag_";
constexpr const char* kSeparator = "__"; // '/' in the flag name
constexpr const char* kExtraFolder = "/flags/extra/";
constexpr const char* kExtensions[] = {".dds", ".tga"};

// Drawing
constexpr uint32_t kFlagTexture = 0x0052FC10; // Country_GetFlagTexture
constexpr unsigned char kFlagTextureEntry[] = {0x56, 0x8B, 0xF0, 0x8B, 0x8E, 0xD0, 0x0B, 0x00, 0x00};
constexpr uint32_t kFlagOwner = 0x012589B8; // g_flagOwner: the atlases and the texture manager
constexpr uint32_t kOwnerDevice = 0x64;     // IDirect3DDevice9*
constexpr uint32_t kOwnerAtlases = 0x6BD6C; // vector<FlagAtlas*> {begin, end, capacity}
// D3DXCreateTextureFromFileInMemoryEx, the import the flag builder uses for the single flags (0x007E55CC).
// Not TextureManager_GetOrLoad: it rounds the size up to a power of two without stretching (filter NONE),
// so a 93x64 flag fills 93/128 of its texture and the one-cell atlas would show the black rest.
constexpr uint32_t kIatCreateTextureFromFileInMemoryEx = 0x00C8A424;
constexpr uint32_t kD3dxDefault = 0xFFFFFFFF;
constexpr uint32_t kD3dxDefaultNonPow2 = 0xFFFFFFFE;
constexpr uint32_t kPoolManaged = 1;

// FlagAtlas (0x44 bytes)
constexpr uint32_t kAtlasBytes = 0x44;
constexpr uint32_t kAtlasTexture = 0x00;
constexpr uint32_t kAtlasCells = 0x14;   // vector of rows (16 bytes: {begin, end, ...} of {u, v} floats)
constexpr uint32_t kAtlasHasFlag = 0x24; // vector<int> by country index: 1 = the country has a cell
constexpr uint32_t kAtlasRows = 0x34;
constexpr uint32_t kAtlasColumns = 0x38;
constexpr uint32_t kAtlasCellWidth = 0x3C;
constexpr uint32_t kAtlasCellHeight = 0x40;
constexpr uint32_t kCells = 8192; // cells of the single row: more than there are country indices

uintptr_t g_flag_texture_trampoline = 0;
extern game::ChoiceEffect g_effect;

// Per country the index of its extra flag's atlas, -1 = none. Function-local statics: first used on the
// game thread, never under the loader lock (docs/CODING.md, 1).
game::ChoiceCache<int>& cache() {
    static game::ChoiceCache<int> v;
    return v;
}

std::map<std::string, int>& g_atlases() {
    static std::map<std::string, int> v;
    return v;
} // path -> atlas, -1 = none

// --- Names -----------------------------------------------------------------------------------------

// `value` as a path under gfx/flags/extra without extension, or empty when it is not one: letters,
// digits, '_' and '/' only, no empty folder, no "__" (it stands for '/' in the flag name).
std::string normalise(std::string value) {
    if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
        value = value.substr(1, value.size() - 2);
    }
    for (char& c : value) {
        if (c == '\\') {
            c = '/';
        }
    }
    for (const char* ext : kExtensions) {
        size_t n = std::strlen(ext);
        if (value.size() > n && _stricmp(value.c_str() + value.size() - n, ext) == 0) {
            value.resize(value.size() - n);
        }
    }
    if (value.empty() || value.front() == '/' || value.back() == '/' ||
        value.find("//") != std::string::npos || value.find(kSeparator) != std::string::npos) {
        return {};
    }
    for (char c : value) {
        bool ok = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_' ||
                  c == '/';
        if (!ok) {
            return {};
        }
    }
    return value;
}

// The path as it goes in the flag's name, `/` as `__`; empty when it is not one.
std::string flag_value(const std::string& value) {
    std::string name;
    for (char c : normalise(value)) {
        if (c == '/') {
            name += kSeparator;
        } else {
            name += c;
        }
    }
    return name;
}

std::string path_of(const std::string& name) {
    std::string path;
    for (size_t i = std::strlen(kFlagPrefix); i < name.size(); ++i) {
        if (name.compare(i, 2, kSeparator) == 0) {
            path += '/';
            ++i;
        } else {
            path += name[i];
        }
    }
    return path;
}

// --- Atlases ---------------------------------------------------------------------------------------

// The file at `file` (a PhysFS path) as a texture of the image's own size (stretched to a power of two
// only where the device needs it), MANAGED; 0 on failure. Kept for the session.
uintptr_t load_texture(uintptr_t owner, const std::string& file) {
    std::vector<char> data = game::read_physfs(file);
    void* device = read<void*>(owner + kOwnerDevice);
    if (data.empty() || !device) {
        logf("change_flag: %s: %s", file.c_str(), data.empty() ? "could not be read" : "no device");
        return 0;
    }
    using LoadFn = HRESULT(WINAPI*)(void*, const void*, UINT, UINT, UINT, UINT, DWORD, DWORD, DWORD, DWORD,
                                    DWORD, DWORD, void*, void*, void**);
    auto load = read<LoadFn>(hooks::exe_va(kIatCreateTextureFromFileInMemoryEx));
    void* texture = nullptr;
    HRESULT hr = load(device, data.data(), static_cast<UINT>(data.size()), kD3dxDefaultNonPow2,
                      kD3dxDefaultNonPow2, kD3dxDefault, 0, 0 /* D3DFMT_UNKNOWN: from the file */,
                      kPoolManaged, kD3dxDefault, kD3dxDefault, 0, nullptr, nullptr, &texture);
    if (FAILED(hr)) {
        logf("change_flag: %s: D3DX error %08lX", file.c_str(), static_cast<unsigned long>(hr));
        return 0;
    }
    return reinterpret_cast<uintptr_t>(texture);
}

// The cell tables every plugin atlas shares (read only): one row of kCells cells at (0, 0), and every
// country index marked as having a cell.
uintptr_t shared_rows() {
    static float* cells = static_cast<float*>(game::game_new(kCells * 2 * sizeof(float)));
    static uintptr_t* row = static_cast<uintptr_t*>(game::game_new(4 * sizeof(uintptr_t)));
    static bool filled = false;
    if (!filled) {
        std::memset(cells, 0, kCells * 2 * sizeof(float));
        row[0] = reinterpret_cast<uintptr_t>(cells);
        row[1] = row[2] = reinterpret_cast<uintptr_t>(cells + kCells * 2);
        row[3] = 0;
        filled = true;
    }
    return reinterpret_cast<uintptr_t>(row);
}

uintptr_t shared_has_flag() {
    static int* ones = static_cast<int*>(game::game_new(kCells * sizeof(int)));
    static bool filled = false;
    if (!filled) {
        for (uint32_t i = 0; i < kCells; ++i) {
            ones[i] = 1;
        }
        filled = true;
    }
    return reinterpret_cast<uintptr_t>(ones);
}

// Appends `atlas` to the game's atlas vector (game heap) and returns its index.
int append_atlas(uintptr_t owner, uintptr_t atlas) {
    auto* vec = reinterpret_cast<uintptr_t**>(owner + kOwnerAtlases); // {begin, end, capacity}
    size_t size = static_cast<size_t>(vec[1] - vec[0]);
    if (vec[1] == vec[2]) {
        size_t capacity = size ? size * 2 : 16;
        auto* grown = static_cast<uintptr_t*>(game::game_new(capacity * sizeof(uintptr_t)));
        if (size) {
            std::memcpy(grown, vec[0], size * sizeof(uintptr_t));
        }
        uintptr_t* old = vec[0];
        vec[0] = grown;
        vec[1] = grown + size;
        vec[2] = grown + capacity;
        if (old) {
            game::game_delete(old);
        }
    }
    *vec[1] = atlas;
    vec[1] = vec[1] + 1;
    return static_cast<int>(size);
}

// The atlas of the extra flag `path`, made on first use; -1 when the file is missing or does not load.
int atlas_for(const std::string& path) {
    auto it = g_atlases().find(path);
    if (it != g_atlases().end()) {
        return it->second;
    }
    int index = -1;
    uintptr_t owner = read<uintptr_t>(hooks::exe_va(kFlagOwner));
    std::string file = owner ? game::find_picture(kExtraFolder, path) : std::string();
    if (owner && file.empty()) {
        report_once(g_effect, "no gfx/flags/extra/" + path + ".dds or .tga; the government's flag is shown");
    }
    uintptr_t texture = file.empty() ? 0 : load_texture(owner, file);
    if (!file.empty() && !texture) {
        report_once(g_effect, file + " did not load; the government's flag is shown");
    }
    uintptr_t first = owner ? read<uintptr_t>(read<uintptr_t>(owner + kOwnerAtlases)) : 0;
    if (texture && first) {
        auto* atlas = static_cast<uint8_t*>(game::game_new(kAtlasBytes));
        std::memset(atlas, 0, kAtlasBytes);
        uintptr_t rows = shared_rows();
        uintptr_t has_flag = shared_has_flag();
        auto put = [&](uint32_t at, uintptr_t v) { std::memcpy(atlas + at, &v, sizeof(v)); };
        put(kAtlasTexture, texture);
        put(kAtlasCells, rows);
        put(kAtlasCells + 4, rows + 16);
        put(kAtlasCells + 8, rows + 16);
        put(kAtlasHasFlag, has_flag);
        put(kAtlasHasFlag + 4, has_flag + kCells * sizeof(int));
        put(kAtlasHasFlag + 8, has_flag + kCells * sizeof(int));
        put(kAtlasRows, 1);
        put(kAtlasColumns, 1);
        put(kAtlasCellWidth, read<uint32_t>(first + kAtlasCellWidth));
        put(kAtlasCellHeight, read<uint32_t>(first + kAtlasCellHeight));
        index = append_atlas(owner, reinterpret_cast<uintptr_t>(atlas));
        logf("change_flag: %s loaded as flag atlas %d", file.c_str(), index);
    }
    g_atlases()[path] = index;
    return index;
}

// The atlas to draw `country` with, or -1 for the government's flag.
int __stdcall extra_flag_atlas(uintptr_t country) {
    if (!country) {
        return -1;
    }
    int index = read<int>(country + game::kCountryIndex);
    if (index < 0 || index >= static_cast<int>(kCells)) {
        return -1;
    }
    auto lock = cache().lock();
    return cache().get(index, country, [](uintptr_t c) {
        std::vector<std::string> names = game::flags_with_prefix(c, kFlagPrefix);
        return names.empty() ? -1 : atlas_for(path_of(names.front()));
    });
}

// Country_GetFlagTexture's entry: EAX = country; the result in EAX, plain RET.
__declspec(naked) void flag_texture_thunk() {
    __asm {
        SE_SAVE_ALL
        push eax
        call extra_flag_atlas
        test eax, eax
        js vanilla
        mov [esp + SE_SAVED_EAX], eax
        SE_RESTORE_ALL
        ret
    vanilla:
        SE_RESTORE_ALL
        jmp g_flag_texture_trampoline
    }
}

// The name shown for the flag at a path: the localisation key `<path, / as __>` (USA/USA_51 -> USA__USA_51)
// when a CSV has it, else the path itself.
std::string title(const std::string& value) {
    std::string path = normalise(value);
    std::string text = path.empty() ? path : game::localised_or_empty(flag_value(value));
    return !text.empty() ? text : path.empty() ? value : path;
}

void forget(int index) {
    cache().forget(index);
}

game::ChoiceEffect g_effect = {
    .keyword = "change_flag",
    .flag_prefix = kFlagPrefix,
    .flag_value = &flag_value,
    .expected = "a path under gfx/flags/extra (letters, digits, _ and /)",
    .default_text = "SE_CHANGE_FLAG_DEFAULT_EFFECT",
    .text = "SE_CHANGE_FLAG_EFFECT",
    .placeholder = "$FLAG$",
    .title = &title,
    .forget = &forget,
};

} // namespace

void install_change_flag(const Config& config) {
    if (!config.change_flag) {
        logf("change_flag: disabled");
        return;
    }
    uintptr_t site = hooks::exe_va(kFlagTexture);
    if (!hooks::expect_bytes(site, kFlagTextureEntry, sizeof(kFlagTextureEntry))) {
        log_off("change_flag: site %08X not recognised, off", kFlagTexture);
        return;
    }
    if (!(g_flag_texture_trampoline = hooks::make_trampoline(site, sizeof(kFlagTextureEntry)))) {
        log_off("change_flag: site %08X could not be copied, off", kFlagTexture);
        return;
    }
    if (!game::install_choice_effect(g_effect)) {
        return;
    }
    if (!hooks::jump_hook(site, kFlagTextureEntry, sizeof(kFlagTextureEntry),
                          reinterpret_cast<uintptr_t>(&flag_texture_thunk))) {
        logf(
            "change_flag: site %08X could not be hooked; the effect keeps the choice but flags do not change",
            kFlagTexture);
        return;
    }
    logf("change_flag: active, change_flag = \"path\" draws gfx/flags/extra/path.tga for the country");
}

} // namespace se::features
