#include "features/multiplayer/build_check.h"

#include <windows.h>
#include <psapi.h>

#include <cstdint>
#include <cstring>
#include <cwctype>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "log.h"

// The fingerprint covers, in a fixed order (sorted by path relative to the game folder, lower case, so
// two installations in different folders agree):
// - the bytes of every loaded DLL in the game folder's mod\ tree (the plugins) and of dinput8.dll (the
//   loader). Other DLLs of the game folder (a d3d9.dll translation layer, overlays) are left out: they
//   differ between players without changing the simulation, which pin_fpu already pins.
// - for each such DLL, the `key = value` lines of the .ini of the same name next to it, sorted by key,
//   except the keys that only act on this machine (kLocalKeys, and any key ending in _log, _profiler or
//   _profiling). An unknown key counts: a false alarm is cheaper than a missed difference.
// FNV-1a over all of it, computed once.

namespace cp::features {

namespace {

// Options that change nothing the other machines compute: display, input, the network wait, logs.
const char* const kLocalKeys[] = {
    // Performance Patch
    "skip_network_wait", "engine_worker_threads", "background_sleep_ms", "mp_host_wait_days", "oos_notice",
    "borderless_fullscreen", "fix_edge_scroll", "edge_scroll_lock", "clipboard_paste", "save_last_ip",
    "join_port", "chat_line_seconds", "compress_flag_cache", "share_flag_atlases", "oos_test_button",
    // Script Extender
    "building_map_mode", "vassal_map_color", "vassal_map_color_own", "event_background",
};
const char* const kLocalSuffixes[] = {"_log", "_profiler", "_profiling"};

bool ends_with(const std::string& s, const char* suffix) {
    size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

bool local_key(const std::string& key) {
    for (const char* k : kLocalKeys) {
        if (key == k) {
            return true;
        }
    }
    for (const char* s : kLocalSuffixes) {
        if (ends_with(key, s)) {
            return true;
        }
    }
    return false;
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

std::string trim(const std::string& s) {
    size_t b = s.find_first_not_of(" \t\r\n");
    size_t e = s.find_last_not_of(" \t\r\n");
    return b == std::string::npos ? std::string() : s.substr(b, e - b + 1);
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
        wchar_t path[MAX_PATH];
        DWORD n = GetModuleFileNameW(modules[i], path, MAX_PATH);
        if (n == 0 || n >= MAX_PATH) {
            continue;
        }
        std::wstring full = path;
        std::wstring low = lower(full);
        if (low.compare(0, game.size(), game) != 0) {
            continue;
        }
        std::wstring rel = low.substr(game.size());
        if (rel == L"dinput8.dll" || (rel.compare(0, 4, L"mod\\") == 0 && ends_with(narrow(rel), ".dll"))) {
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

// The settings of the ini next to `dll`, local keys left out; returns how many were hashed.
int add_settings(Hash& hash, const std::wstring& dll) {
    std::wstring ini = dll.substr(0, dll.size() - 4) + L".ini";
    std::ifstream in(ini, std::ios::binary);
    std::map<std::string, std::string> settings;
    std::string line;
    while (std::getline(in, line)) {
        size_t hash_at = line.find('#');
        if (hash_at != std::string::npos) {
            line.resize(hash_at);
        }
        size_t eq = line.find('=');
        if (eq == std::string::npos) {
            continue;
        }
        std::string key = trim(line.substr(0, eq));
        if (!key.empty() && !local_key(key)) {
            settings[key] = trim(line.substr(eq + 1));
        }
    }
    for (const auto& [key, value] : settings) {
        hash.add(key);
        hash.add(value);
    }
    return static_cast<int>(settings.size());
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
        files += (files.empty() ? "" : ", ") + name + (settings ? " + " + std::to_string(settings) + " settings" : "");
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
