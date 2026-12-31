#include "game/physfs.h"

#include "game/objects.h"
#include "hooks/memory.h"

namespace se::game {

namespace {

constexpr const char* kExtensions[] = {".dds", ".tga"};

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

} // namespace se::game
