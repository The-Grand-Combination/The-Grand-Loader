#include "features/multiplayer/build_check.h"

#include <windows.h>
#include <psapi.h>

#include <cstdint>
#include <cstdio>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <string_view>

#include "tgl/support/submods.h"

#include "features/multiplayer/build_settings.h"
#include "log.h"

// The manifest covers, by path relative to the game folder in lower case, so that two installations in
// different folders agree:
// - the bytes of every loaded DLL in the game folder's mod\ tree (the plugins) and of dinput8.dll (the
//   loader). Other DLLs of the game folder (a d3d9.dll translation layer, overlays) are left out: they
//   differ between players without changing the simulation, which pin_fpu already pins.
// - for each such DLL, the settings of the .ini of the same name next to it that every machine must share
//   (shared_settings).
// - for each such DLL, the .txt files of the common\ folder next to it (add_scripts).
// - whether a ticked mod turns the treaty system on (tgl::treaty_requested).
// The fingerprint is FNV-1a over its entries in name order.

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

std::string read_file(const std::wstring& path) {
    std::ifstream in(path, std::ios::binary);
    return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
}

std::string hash_text(const std::string& data) {
    Hash hash;
    hash.add(data.data(), data.size());
    char out[9];
    std::snprintf(out, sizeof(out), "%08X", hash.h);
    return out;
}

// The settings of the ini next to the DLL `full`; returns how many were added.
int add_settings(Manifest& manifest, const std::string& name, const std::wstring& full) {
    std::ifstream in(full.substr(0, full.size() - 4) + L".ini", std::ios::binary);
    std::map<std::string, std::string> settings = shared_settings(in);
    for (const auto& [key, value] : settings) {
        add_entry(manifest, "set " + name + ":" + key, value);
    }
    return static_cast<int>(settings.size());
}

// The script files in the common\ folder next to the DLL `full` (the Script Extender's treaty CBs, partitions
// and interests), without their CRs; *.generated.txt is written at every start from files that are covered
// already. Returns how many were added.
int add_scripts(Manifest& manifest, const std::string& name, const std::wstring& full) {
    std::wstring folder = full.substr(0, full.rfind(L'\\') + 1) + L"common\\";
    std::string shown = name.substr(0, name.rfind('\\') + 1) + "common\\";
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((folder + L"*.txt").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return 0;
    }
    int count = 0;
    do {
        std::wstring file = lower(data.cFileName);
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) && !ends_with(file, L".generated.txt")) {
            std::string text = read_file(folder + data.cFileName);
            std::erase(text, '\r');
            add_entry(manifest, "file " + shown + narrow(file), hash_text(text));
            count++;
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    return count;
}

struct Build {
    Manifest manifest;
    uint32_t fingerprint = 0;
};

Build compute() {
    Build build;
    std::string files;
    for (const auto& [rel, full] : covered_modules()) {
        std::string name = narrow(rel);
        add_entry(build.manifest, "dll " + name, hash_text(read_file(full)));
        int settings = add_settings(build.manifest, name, full);
        int scripts = add_scripts(build.manifest, name, full);
        files += (files.empty() ? "" : ", ") + name;
        files += settings ? " + " + std::to_string(settings) + " settings" : "";
        files += scripts ? " + " + std::to_string(scripts) + " script files" : "";
    }
    // On in the Script Extender only when a ticked mod asks for it, which no ini or DLL shows.
    bool treaty = tgl::treaty_requested(host().game_dir, GetCommandLineW());
    add_entry(build.manifest, "treaty", treaty ? "on" : "off");
    files += treaty ? ", the treaty system" : "";

    Hash hash;
    for (const auto& [name, value] : build.manifest) {
        hash.add(name);
        hash.add(value);
    }
    build.fingerprint = hash.h;
    logf("build_check: fingerprint %08X over %s", hash.h, files.empty() ? "nothing" : files.c_str());
    return build;
}

// First call from the game thread, never under the loader lock.
const Build& build() {
    static const Build value = compute();
    return value;
}

}  // namespace

const Manifest& build_manifest() { return build().manifest; }

uint32_t build_fingerprint() { return build().fingerprint; }

}  // namespace cp::features
