#include "features/immigration/gui_file.h"

#include <windows.h>

#include <cstdint>
#include <fstream>
#include <string>
#include <vector>

#include "tgl/support/mod_files.h"

#include "features/immigration/gui_insert.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "game/physfs.h"
#include "game/script.h"
#include "game/script_text.h"
#include "hooks/memory.h"
#include "log.h"

// EU3App_LoadResources reads every interface/*.gui with a FileReader (0x0098FFC0, thiscall (reader; const
// std::string* path) RET 4); 0x00636717 is the CALL of that loop: ECX = reader (kept in ESI too), the path is the
// local at [EBP-0x2C], which only the log line reads afterwards. For province_interface.gui the reader gets the
// path of our copy instead: the file the game would read, whichever mod it is from, with the button and the window
// of interface/direct_immigration.txt inserted (gui_insert.cpp). It is written to
// province_interface.generated.gui in the plugin's folder, outside interface/ so the game never lists it by itself.
// Whenever that cannot be done the game reads its own file. Display only: the choices are commands (choices.cpp).
//
// The sprites, the arrow and the texts are plain files of the submod, read by the game. A mod that replaces
// "localisation" may hide the submod's CSV, so the texts the .gui names are added when missing.

namespace se::features::immigration {

namespace {

using game::GameString;

constexpr uint32_t kFileReaderCtor = 0x0098FFC0;
constexpr uint32_t kGuiReaderCall = 0x00636717;

constexpr const char* kGuiName = "province_interface.gui";
constexpr const wchar_t* kPartsFile = L"interface\\direct_immigration.txt";
constexpr const char* kGeneratedName = "province_interface.generated.gui";
constexpr const wchar_t* kGeneratedFile = L"\\province_interface.generated.gui";
constexpr const char* kTextPrefix = "\"DIRECT_IMMIGRATION_";

uintptr_t g_reader_ctor = 0;

// A mod with `replace_path = "interface"` may hide the submod's .gfx, and the window would name sprites that do
// not exist. Fine when that mod has the files itself.
bool sprites_may_be_hidden(const std::wstring& parts_path) {
    for (const std::wstring& mod_file : tgl::mod_arguments(GetCommandLineW())) {
        tgl::ModEntries entries;
        tgl::read_mod_entries(host().game_dir, mod_file, entries);
        std::wstring folder;
        bool replaces = false;
        for (const auto& [key, value] : entries) {
            if (key == "path") {
                folder.assign(value.begin(), value.end());
            }
            replaces = replaces || (key == "replace_path" && value == "interface");
        }
        for (wchar_t& c : folder) {
            c = c == L'/' ? L'\\' : c;
        }
        std::wstring own = std::wstring(host().game_dir) + L"\\" + folder + L"\\" + kPartsFile;
        if (replaces && _wcsicmp(own.c_str(), parts_path.c_str()) != 0) {
            return true;
        }
    }
    return false;
}

// The path of the copy with our window, or empty to leave `path` as it is.
std::string with_window(const std::string& path) {
    std::wstring parts_path = game::game_file(kPartsFile);
    if (parts_path.empty()) {
        return {}; // no submod; the mod's own .gui may still have the window
    }
    if (sprites_may_be_hidden(parts_path)) {
        logf("direct_immigration: a mod replaces interface/ and lacks the submod's files; window not added");
        return {};
    }
    std::string parts = game::read_file(parts_path);
    std::vector<char> data = game::read_physfs(path);
    std::string why;
    std::string merged = insert_window(std::string(data.begin(), data.end()), parts, why);
    if (merged.empty()) {
        logf("direct_immigration: window not added to %s: %s", path.c_str(), why.c_str());
        return {};
    }
    std::string folder = game::game_relative(host().plugin_dir);
    std::ofstream out(std::wstring(host().plugin_dir) + kGeneratedFile, std::ios::binary | std::ios::trunc);
    out << merged;
    out.close();
    if (!out || folder.empty()) {
        logf("direct_immigration: %s could not be written; window not added", kGeneratedName);
        return {};
    }
    std::vector<std::string> keys;
    for (const std::string& word : game::script_words(parts)) {
        if (word.size() > 2 && word.starts_with(kTextPrefix)) {
            keys.push_back(word.substr(1, word.size() - 2)); // without its quotes
        }
    }
    int added = game::add_missing_texts(keys);
    logf("direct_immigration: button and window added to %s (%d texts too)", path.c_str(), added);
    return folder + "/" + kGeneratedName;
}

// Replaces the CALL FileReader_ctor of the .gui loop.
uintptr_t __fastcall open_gui(uintptr_t reader, void*, const GameString* path) {
    using CtorFn = uintptr_t(__fastcall*)(uintptr_t, void*, const GameString*);
    auto ctor = reinterpret_cast<CtorFn>(g_reader_ctor);
    std::string name = GameString::copy(reinterpret_cast<uintptr_t>(path));
    size_t slash = name.find_last_of("/\\");
    if (_stricmp(name.c_str() + (slash == std::string::npos ? 0 : slash + 1), kGuiName) == 0) {
        std::string ours = with_window(name);
        if (!ours.empty()) {
            GameString our_path(ours);
            return ctor(reader, nullptr, &our_path);
        }
    }
    return ctor(reader, nullptr, path);
}

} // namespace

bool hook_gui_file() {
    g_reader_ctor = hooks::exe_va(kFileReaderCtor);
    if (!hooks::redirect_call(hooks::exe_va(kGuiReaderCall), g_reader_ctor,
                              reinterpret_cast<uintptr_t>(&open_gui))) {
        log_off("direct_immigration: site %08X not recognised, the window is only in mods that have it in "
                "their own province_interface.gui",
                kGuiReaderCall);
        return false;
    }
    return true;
}

} // namespace se::features::immigration
