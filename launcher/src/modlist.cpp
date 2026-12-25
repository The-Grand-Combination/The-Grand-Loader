#include "modlist.h"

#include <windows.h>

#include <algorithm>
#include <cwchar>
#include <string_view>

#include "tgl/support/mod_files.h"

#include "log.h"

namespace tgl {

namespace {

constexpr std::string_view kLoaderTag = "loader";

// The .mod files are in the system code page, as the game reads them.
std::wstring widen(std::string_view s) {
    int n = MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), nullptr, 0);
    std::wstring out(static_cast<size_t>(n > 0 ? n : 0), L'\0');
    MultiByteToWideChar(CP_ACP, 0, s.data(), static_cast<int>(s.size()), out.data(), n);
    return out;
}

bool starts_with_mod(const std::wstring& path) {
    return path.size() > 4 && _wcsnicmp(path.c_str(), L"mod", 3) == 0 &&
           (path[3] == L'\\' || path[3] == L'/');
}

std::wstring full_path(const std::wstring& path) {
    std::wstring out(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetFullPathNameW(path.c_str(), static_cast<DWORD>(out.size()), out.data(), nullptr);
        if (n == 0) {
            return path;
        }
        if (n < out.size()) {
            out.resize(n);
            return out;
        }
        out.resize(n);
    }
}

bool already_declared(const std::vector<PluginEntry>& plugins, const std::wstring& dll) {
    return std::any_of(plugins.begin(), plugins.end(),
                       [&](const PluginEntry& p) { return _wcsicmp(p.dll.c_str(), dll.c_str()) == 0; });
}

// Every `load = "<path>"` of one .mod file (mod_file as given with -mod=, relative to the game folder).
void read_mod_file(const std::wstring& game_dir, const std::wstring& mod_file,
                   std::vector<PluginEntry>& plugins) {
    ModEntries entries;
    if (!read_mod_entries(game_dir, mod_file, entries)) {
        log::linef(kLoaderTag, "%s: cannot be read, no plugins from it", log::narrow(mod_file).c_str());
        return;
    }
    for (const auto& [key, value] : entries) {
        if (key != "load" || value.empty()) {
            continue;
        }
        std::wstring relative = widen(value);
        std::replace(relative.begin(), relative.end(), L'/', L'\\');
        std::wstring dll = full_path(game_dir + (starts_with_mod(relative) ? L"\\" : L"\\mod\\") + relative);
        if (already_declared(plugins, dll)) {
            log::linef(kLoaderTag, "%s: %s already declared, loaded once", log::narrow(mod_file).c_str(),
                       log::narrow(dll).c_str());
            continue;
        }
        size_t slash = dll.find_last_of(L'\\');
        std::wstring base = slash == std::wstring::npos ? dll : dll.substr(slash + 1);
        size_t dot = base.find_last_of(L'.');
        PluginEntry entry;
        entry.name = dot == std::wstring::npos ? base : base.substr(0, dot);
        entry.dll = dll;
        entry.plugin_dir = slash == std::wstring::npos ? game_dir : dll.substr(0, slash);
        entry.config_file = entry.plugin_dir + L"\\" + entry.name + L".ini";
        entry.mod_file = mod_file;
        plugins.push_back(std::move(entry));
    }
}

} // namespace

std::vector<PluginEntry> discover_plugins(const std::wstring& game_dir, const std::wstring& command_line) {
    std::vector<PluginEntry> plugins;
    std::vector<std::wstring> mods = mod_arguments(command_line);
    for (const std::wstring& mod_file : mods) {
        read_mod_file(game_dir, mod_file, plugins);
    }
    if (mods.empty()) {
        log::line(kLoaderTag, "no -mod= on the command line: plugins are declared by load = in a .mod file");
    }
    return plugins;
}

} // namespace tgl
