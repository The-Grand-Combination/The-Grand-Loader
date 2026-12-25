#include "loader.h"

#include <windows.h>

#include <cwchar>
#include <string>
#include <string_view>
#include <vector>

#include "tgl/plugin_api.h"

#include "log.h"
#include "modlist.h"
#include "version_label.h"

namespace tgl {

namespace {

constexpr std::string_view kLoaderTag = "loader";

struct LoadedPlugin {
    TGL_HostApi api;
    std::string name;
    std::wstring game_dir;
    std::wstring config_file;
    std::wstring plugin_dir;
};

// Plugins keep the HostApi pointer, so each plugin is heap-allocated once and never moved or freed.
std::vector<LoadedPlugin*> g_plugins;

// The full path of the running exe; the buffer grows until the path fits (paths can exceed MAX_PATH).
std::wstring exe_path() {
    std::wstring path(MAX_PATH, L'\0');
    for (;;) {
        DWORD n = GetModuleFileNameW(nullptr, path.data(), static_cast<DWORD>(path.size()));
        if (n == 0) {
            return std::wstring();
        }
        if (n < path.size()) {
            path.resize(n);
            return path;
        }
        path.resize(path.size() * 2);
    }
}

bool is_target_process(const std::wstring& exe) {
    size_t slash = exe.find_last_of(L"\\/");
    std::wstring file = slash == std::wstring::npos ? exe : exe.substr(slash + 1);
    return _wcsicmp(file.c_str(), L"v2game.exe") == 0;
}

// SizeOfImage of a loaded module, from its PE header: no psapi call under the loader lock.
uint32_t image_size(HMODULE module) {
    auto base = reinterpret_cast<const unsigned char*>(module);
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    return reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew)->OptionalHeader.SizeOfImage;
}

void plugin_log(const TGL_HostApi* host, const char* message) {
    log::line(host && host->plugin_name ? host->plugin_name : "plugin", message ? message : "");
}

// True when the plugin's TGL_PluginInit ran and returned 0.
bool load_plugin(const PluginEntry& entry, const std::wstring& game_dir) {
    const std::wstring& dll = entry.dll;
    if (GetFileAttributesW(dll.c_str()) == INVALID_FILE_ATTRIBUTES) {
        log::linef(kLoaderTag, "%s: %s not found (load = in %s), ignoring", log::narrow(entry.name).c_str(),
                   log::narrow(dll).c_str(), log::narrow(entry.mod_file).c_str());
        return false;
    }

    HMODULE module = LoadLibraryW(dll.c_str());
    if (!module) {
        log::linef(kLoaderTag, "failed to load %s (error %lu)", log::narrow(dll).c_str(), GetLastError());
        return false;
    }
    auto init = reinterpret_cast<TGL_PluginInitFn>(GetProcAddress(module, "TGL_PluginInit"));
    if (!init) {
        log::linef(kLoaderTag, "%s does not export TGL_PluginInit, ignoring",
                   log::narrow(entry.name).c_str());
        FreeLibrary(module);
        return false;
    }

    HMODULE game_exe = GetModuleHandleW(nullptr);
    auto* plugin = new LoadedPlugin{};
    plugin->name = log::narrow(entry.name);
    plugin->game_dir = game_dir;
    plugin->config_file = entry.config_file;
    plugin->plugin_dir = entry.plugin_dir;
    plugin->api = TGL_HostApi{
        .api_version = TGL_PLUGIN_API_VERSION,
        .struct_size = sizeof(TGL_HostApi),
        .plugin_name = plugin->name.c_str(),
        .game_dir = plugin->game_dir.c_str(),
        .config_file = plugin->config_file.c_str(),
        .plugin_dir = plugin->plugin_dir.c_str(),
        .exe_base = game_exe,
        .exe_size = image_size(game_exe),
        .log = plugin_log,
    };
    g_plugins.push_back(plugin);

    log::linef(kLoaderTag, "loading %s (load = in %s)", log::narrow(dll).c_str(),
               log::narrow(entry.mod_file).c_str());
    int rc = init(&plugin->api);
    if (rc != 0) {
        log::linef(kLoaderTag, "%s returned %d from TGL_PluginInit", plugin->name.c_str(), rc);
        return false;
    }
    return true;
}

} // namespace

void loader_init() {
    std::wstring exe = exe_path();
    if (!is_target_process(exe)) {
        return;
    }
    std::wstring game_dir = exe.substr(0, exe.find_last_of(L"\\/"));

    log::open(game_dir + L"\\the_grand_loader.log");
    log::linef(kLoaderTag, "The Grand Loader %s", TGL_VERSION);

    std::vector<PluginEntry> entries = discover_plugins(game_dir, GetCommandLineW());
    log::linef(kLoaderTag, "%zu plugin(s) declared by load = in the -mod= files", entries.size());
    size_t loaded = 0;
    for (const PluginEntry& entry : entries) {
        if (load_plugin(entry, game_dir)) {
            loaded++;
        }
    }
    log::linef(kLoaderTag, "%zu plugin(s) loaded", loaded);

    if (loaded > 0) {
        HMODULE game_exe = GetModuleHandleW(nullptr);
        bool ok = patch_version_label(game_exe, image_size(game_exe), " - The Grand Loader");
        log::line(kLoaderTag, ok ? "version label patched" : "version label site not found, label unchanged");
    }
}

} // namespace tgl
