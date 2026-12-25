#include "game/localisation.h"

#include <windows.h>

#include <algorithm>
#include <fstream>
#include <mutex>
#include <optional>
#include <set>
#include <string_view>

#include "tgl/support/mod_files.h"

#include "log.h"

namespace se::game {

namespace {

std::string_view trim(std::string_view s) {
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) {
        s.remove_prefix(1);
    }
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) {
        s.remove_suffix(1);
    }
    return s;
}

struct ModFolders {
    std::vector<std::wstring> folders;  // absolute, in load order
    bool replaces_localisation = false;
};

// The `path = "mod/X"` and `replace_path = "localisation"` of the .mod files given with -mod=.
ModFolders mod_folders(const std::wstring& game_dir) {
    ModFolders out;
    for (const std::wstring& mod_file : tgl::mod_arguments(GetCommandLineW())) {
        tgl::ModEntries entries;
        tgl::read_mod_entries(game_dir, mod_file, entries);
        for (const auto& [key, value] : entries) {
            if (key == "path" && !value.empty()) { // `path = ""` (the plugin .mod files): no folder
                std::wstring folder = game_dir + L"\\" + std::wstring(value.begin(), value.end());
                std::replace(folder.begin(), folder.end(), L'/', L'\\');
                out.folders.push_back(folder);
            } else if (key == "replace_path" && value == "localisation") {
                out.replaces_localisation = true;
            }
        }
    }
    return out;
}

// *.csv of `folder`, sorted by name (the game's order).
std::vector<std::wstring> csv_files(const std::wstring& folder) {
    std::vector<std::wstring> names;
    WIN32_FIND_DATAW data;
    HANDLE find = FindFirstFileW((folder + L"\\*.csv").c_str(), &data);
    if (find == INVALID_HANDLE_VALUE) {
        return names;
    }
    do {
        if (!(data.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY)) {
            names.push_back(data.cFileName);
        }
    } while (FindNextFileW(find, &data));
    FindClose(find);
    std::sort(names.begin(), names.end());
    return names;
}

using Texts = std::map<std::string, std::string>;

// The definitions of `keys` in the files; the ones without a definition are missing.
Texts read_files(const std::vector<std::string>& keys) {
    std::map<std::string, std::string> found;
    std::set<std::string> wanted(keys.begin(), keys.end());

    std::wstring game_dir = host().game_dir;
    ModFolders mods = mod_folders(game_dir);
    std::vector<std::wstring> folders;
    for (const std::wstring& mod : mods.folders) {
        folders.push_back(mod + L"\\localisation");
    }
    if (!mods.replaces_localisation) {
        folders.push_back(game_dir + L"\\localisation");
    }
    folders.push_back(std::wstring(host().plugin_dir) + L"\\localisation");  // ours last: a mod may override

    std::set<std::wstring> seen_files;
    for (const std::wstring& folder : folders) {
        for (const std::wstring& name : csv_files(folder)) {
            if (!seen_files.insert(name).second) {
                continue;  // replaced by a mod file of the same name
            }
            std::ifstream in(folder + L"\\" + name, std::ios::binary);
            std::string line;
            while (std::getline(in, line) && found.size() < wanted.size()) {
                size_t first = line.find(';');
                if (first == std::string::npos) {
                    continue;
                }
                std::string key = line.substr(0, first);
                if (!wanted.count(key) || found.count(key)) {
                    continue;
                }
                size_t second = line.find(';', first + 1);
                std::string_view text(line.data() + first + 1,
                                      (second == std::string::npos ? line.size() : second) - first - 1);
                // The game's loader turns "\n" into a newline; text passed as a missing key is not.
                std::string value(trim(text));
                for (size_t at = value.find("\\n"); at != std::string::npos; at = value.find("\\n", at + 1)) {
                    value.replace(at, 2, "\n");
                }
                found[key] = value;
            }
        }
    }
    return found;
}

}  // namespace

Texts read_localisation(const std::vector<std::string>& keys) {
    // Every key asked for so far; no text = no definition. Function-local statics: first used from a hook,
    // never under the loader lock (docs/CODING.md, 1).
    static std::mutex mutex;
    static std::map<std::string, std::optional<std::string>> known;
    std::lock_guard<std::mutex> lock(mutex);
    std::vector<std::string> unread;
    for (const std::string& key : keys) {
        if (!known.count(key)) {
            unread.push_back(key);
        }
    }
    if (!unread.empty()) {
        Texts read = read_files(unread);
        for (const std::string& key : unread) {
            auto it = read.find(key);
            known[key] = it == read.end() ? std::nullopt : std::optional<std::string>(it->second);
        }
    }
    Texts found;
    for (const std::string& key : keys) {
        if (const std::optional<std::string>& text = known[key]) {
            found[key] = *text;
        }
    }
    return found;
}

std::string localised_or_empty(const std::string& key) {
    Texts texts = read_localisation({key});
    return texts[key];
}

std::string localised(const std::string& key) {
    std::string text = localised_or_empty(key);
    return text.empty() ? key : text;
}

std::wstring game_file(const std::wstring& relative) {
    std::wstring game_dir = host().game_dir;
    for (const std::wstring& folder : mod_folders(game_dir).folders) {
        std::wstring path = folder + L"\\" + relative;
        if (GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES) {
            return path;
        }
    }
    std::wstring path = game_dir + L"\\" + relative;
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES ? path : std::wstring();
}

}  // namespace se::game
