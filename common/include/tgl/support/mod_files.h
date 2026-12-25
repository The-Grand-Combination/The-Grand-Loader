#pragma once

#include <string>
#include <string_view>
#include <utility>
#include <vector>

// The .mod files the game was started with. Kernel32 and file reads only: the loader uses it under the
// loader lock, where shell32's CommandLineToArgvW must not be called (docs/CODING.md, 1).

namespace tgl {

// The arguments of a command line, the program included, split as CommandLineToArgvW does.
std::vector<std::wstring> split_command_line(std::wstring_view command_line);

// What each -mod= of the command line names, in order.
std::vector<std::wstring> mod_arguments(std::wstring_view command_line);

// Every `key = value` of a .mod file, in order, without quotes and `#` comments; `mod_file` as given with
// -mod=, relative to the game folder or absolute. False when it cannot be read.
using ModEntries = std::vector<std::pair<std::string, std::string>>;
bool read_mod_entries(const std::wstring& game_dir, const std::wstring& mod_file, ModEntries& out);

} // namespace tgl
