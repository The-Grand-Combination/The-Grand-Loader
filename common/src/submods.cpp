#include "tgl/support/submods.h"

#include <windows.h>

#include <algorithm>

#include "tgl/support/mod_files.h"

namespace tgl {

namespace {

bool exists(const std::wstring& path) {
    return GetFileAttributesW(path.c_str()) != INVALID_FILE_ATTRIBUTES;
}

} // namespace

bool treaty_requested(const std::wstring& game_dir, std::wstring_view command_line) {
    for (const std::wstring& mod_file : mod_arguments(command_line)) {
        ModEntries entries;
        read_mod_entries(game_dir, mod_file, entries);
        for (const auto& [key, value] : entries) {
            if (key == "script_extender" && value == "treaty") {
                return true;
            }
            if (key != "path" || value.empty()) {
                continue;
            }
            std::wstring folder = game_dir + L"\\" + std::wstring(value.begin(), value.end());
            std::replace(folder.begin(), folder.end(), L'/', L'\\');
            if (!exists(folder + L"\\script_extender.dll") &&
                (exists(folder + L"\\common\\se_partitions.txt") ||
                 exists(folder + L"\\common\\ai_interests.txt"))) {
                return true;
            }
        }
    }
    return false;
}

} // namespace tgl
