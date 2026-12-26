#include "features/multiplayer/build_check.h"

#include <windows.h>
#include <psapi.h>

#include <cstdint>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>
#include <vector>

#include "tgl/support/submods.h"

#include "features/multiplayer/build_settings.h"
#include "log.h"

// The fingerprint covers, in a fixed order (sorted by path relative to the game folder, lower case, so
// two installations in different folders agree):
// - the bytes of every loaded DLL in the game folder's mod\ tree (the plugins) and of dinput8.dll (the
//   loader). Other DLLs of the game folder (a d3d9.dll translation layer, overlays) are left out: they
//   differ between players without changing the simulation, which pin_fpu already pins.
// - for each such DLL, the settings of the .ini of the same name next to it that every machine must share
//   (shared_settings), sorted by key.
// - for each such DLL, the .txt files of the common\ folder next to it (add_scripts).
// - whether a ticked mod turns the treaty system on (tgl::treaty_requested).
// FNV-1a over all of it, computed once.

namespace cp::features {

namespace {

bool ends_with(const std::wstring& s, std::wstring_view suffix) {
    return s.size() >= suffix.size() && s.compare(s.size() - suffix.size(), suffix.size(), suffix) == 0;
}

std::wstring lower(std::wstring s) {
    for (wchar_t& c : s) {
        c = static_cast<wchar_t>(towlower(c));
    }
    return s;
}

std::string narrow(const std::wstring& s) {
    std::string out;
    for (wchar_t c : s) {
        out += c < 0x80 ? static_cast<char>(c) : '?';
    }
    return out;
}

struct Hash {
    uint32_t h = 2166136261u;
    void add(const void* data, size_t n) {
        const auto* p = static_cast<const unsigned char*>(data);
        for (size_t i = 0; i < n; i++) {
            h ^= p[i];
            h *= 16777619u;
        }
    }
    void add(const std::string& s) { add(s.data(), s.size() + 1); }  // with the terminator as separator
};

// The full path of a module, however long; empty on failure.
std::wstring module_path(HMODULE module) {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(module, path.data(), static_cast<DWORD>(path.size()));
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

// The relative paths (lower case) of the DLLs the fingerprint covers, with their full paths.
std::map<std::wstring, std::wstring> covered_modules() {
    std::map<std::wstring, std::wstring> out;
    std::wstring game = lower(host().game_dir) + L"\\";
    HMODULE modules[512];
    DWORD needed = 0;
    if (!K32EnumProcessModules(GetCurrentProcess(), modules, sizeof(modules), &needed)) {
        return out;
    }
    DWORD count = needed / sizeof(HMODULE);
    for (DWORD i = 0; i < count && i < std::size(modules); i++) {
        std::wstring full = module_path(modules[i]);
        std::wstring low = lower(full);
        if (low.compare(0, game.size(), game) != 0) {
            continue;
        }
        std::wstring rel = low.substr(game.size());
        if (rel == L"dinput8.dll" || (rel.compare(0, 4, L"mod\\") == 0 && ends_with(rel, L".dll"))) {
            out[rel] = full;
        }
    }
    return out;
}

bool add_file(Hash& hash, const std::wstring& path) {
    std::ifstream in(path, std::ios::binary);
    if (!in) {
        return false;
    }
    std::vector<char> data((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    hash.add(data.data(), data.size());
    return true;
}

// The settings of the ini next to `dll`; returns how many were hashed.
int add_settings(Hash& hash, const std::wstring& dll) {
    std::ifstream in(dll.substr(0, dll.size() - 4) + L".ini", std::ios::binary);
    std::map<std::string, std::string> settings = shared_settings(in);
    for (const auto& [key, value] : settings) {
        hash.add(key);
        hash.add(value);
    }
    return static_cast<int>(settings.size());
}

// The script files in the common\ folder next to `dll` (the Script Extender's treaty CBs, partitions and
// interests), sorted by name, without their CRs; *.generated.txt is written at every start from files
// that are covered already. Returns how many were hashed.
int add_scripts(Hash& hash, const std::wstring& dll) {
    std::wstring folder = dll.substr(0, dll.rfind(L'\\') + 1) + L"common\\";
    std::map<std::wstring, std::wstring> files;  // lower-case name -> path
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((folder + L"*.txt").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return 0;
    }
    do {
        std::wstring name = lower(data.cFileName);
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !ends_with(name, L".generated.txt")) {
            files[name] = folder + data.cFileName;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    for (const auto& [name, path] : files) {
        hash.add(narrow(name));
        std::ifstream in(path, std::ios::binary);
        std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
        std::erase(text, '\r');
        hash.add(text);
    }
    return static_cast<int>(files.size());
}

uint32_t compute() {
    Hash hash;
    std::string files;
    for (const auto& [rel, full] : covered_modules()) {
        std::string name = narrow(rel);
        hash.add(name);
        if (!add_file(hash, full)) {
            hash.add(std::string("unreadable"));
        }
        int settings = add_settings(hash, full);
        int scripts = add_scripts(hash, full);
        files += (files.empty() ? "" : ", ") + name;
        files += settings ? " + " + std::to_string(settings) + " settings" : "";
        files += scripts ? " + " + std::to_string(scripts) + " script files" : "";
    }
    // On in the Script Extender only when a ticked mod asks for it, which no ini or DLL shows.
    if (tgl::treaty_requested(host().game_dir, GetCommandLineW())) {
        hash.add(std::string("treaty"));
        files += ", the treaty system";
    }
    logf("build_check: fingerprint %08X over %s", hash.h, files.empty() ? "nothing" : files.c_str());
    return hash.h;
}

}  // namespace

uint32_t build_fingerprint() {
    static const uint32_t value = compute();  // first call from the game thread, never under the loader lock
    return value;
}

}  // namespace cp::features
