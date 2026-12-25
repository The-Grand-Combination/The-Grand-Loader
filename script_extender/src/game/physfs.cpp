#include "game/physfs.h"

#include <windows.h>

#include "game/objects.h"
#include "hooks/memory.h"

namespace se::game {

namespace {

constexpr const char* kExtensions[] = {".dds", ".tga"};
constexpr long long kMaxFile = 64 << 20;

bool exists(const std::string& path) {
    return fn<int(__cdecl*)(const char*)>(kPhysfsExists)(path.c_str()) != 0;
}

} // namespace

std::string find_picture(const char* folder, const std::string& name) {
    uintptr_t paths = read<uintptr_t>(hooks::exe_va(kSearchPaths));
    if (!paths) {
        return {};
    }
    int mode = read<int>(paths + kSearchMode);
    std::vector<std::string> roots;
    if (mode == 1 || mode == 2) {
        roots.push_back(GameString::copy(paths + kModFolders + kGfxFolder * kFolderSize));
    }
    if (mode != 1) {
        roots.push_back(GameString::copy(paths + kGameFolders + kGfxFolder * kFolderSize));
    }
    for (const std::string& root : roots) {
        for (const char* extension : kExtensions) {
            std::string path = root + folder + name + extension;
            if (exists(path)) {
                return path;
            }
        }
    }
    return {};
}

// Through the exe's PhysFS exports: a mod's file can be found under the game's path, so it cannot be opened
// from the disk by it.
std::vector<char> read_physfs(const std::string& path) {
    HMODULE exe = GetModuleHandleW(nullptr);
    using OpenFn = void*(__cdecl*)(const char*);
    using LengthFn = long long(__cdecl*)(void*);
    using ReadFn = long long(__cdecl*)(void*, void*, unsigned, unsigned);
    using CloseFn = int(__cdecl*)(void*);
    auto open = reinterpret_cast<OpenFn>(GetProcAddress(exe, "PHYSFS_openRead"));
    auto length = reinterpret_cast<LengthFn>(GetProcAddress(exe, "PHYSFS_fileLength"));
    auto read_bytes = reinterpret_cast<ReadFn>(GetProcAddress(exe, "PHYSFS_read"));
    auto close = reinterpret_cast<CloseFn>(GetProcAddress(exe, "PHYSFS_close"));
    std::vector<char> data;
    void* handle = open && length && read_bytes && close ? open(path.c_str()) : nullptr;
    if (!handle) {
        return data;
    }
    long long size = length(handle);
    if (size > 0 && size < kMaxFile) {
        data.resize(static_cast<size_t>(size));
        if (read_bytes(handle, data.data(), 1, static_cast<unsigned>(size)) != size) {
            data.clear();
        }
    }
    close(handle);
    return data;
}

} // namespace se::game
