#include "tgl/support/mod_files.h"

#include <algorithm>
#include <cwchar>
#include <fstream>

namespace tgl {

namespace {

std::string_view trim(std::string_view s) {
    size_t first = s.find_first_not_of(" \t");
    if (first == std::string_view::npos) {
        return {};
    }
    size_t last = s.find_last_not_of(" \t\r");
    return last == std::string_view::npos || last < first ? std::string_view()
                                                          : s.substr(first, last - first + 1);
}

// The line up to its `#` comment; a `#` inside quotes is part of the value.
std::string_view strip_comment(std::string_view line) {
    bool quoted = false;
    for (size_t i = 0; i < line.size(); ++i) {
        if (line[i] == '"') {
            quoted = !quoted;
        } else if (line[i] == '#' && !quoted) {
            return line.substr(0, i);
        }
    }
    return line;
}

bool is_space(wchar_t c) {
    return c == L' ' || c == L'\t';
}

} // namespace

std::vector<std::wstring> split_command_line(std::wstring_view line) {
    std::vector<std::wstring> args;
    size_t i = 0;
    // The program: up to the closing quote, or to the first space; backslashes mean nothing in it.
    std::wstring program;
    if (!line.empty() && line[0] == L'"') {
        for (i = 1; i < line.size() && line[i] != L'"'; ++i) {
            program += line[i];
        }
        ++i;
    } else {
        for (; i < line.size() && !is_space(line[i]); ++i) {
            program += line[i];
        }
    }
    args.push_back(program);

    while (true) {
        while (i < line.size() && is_space(line[i])) {
            ++i;
        }
        if (i >= line.size()) {
            return args;
        }
        std::wstring arg;
        bool quoted = false;
        while (i < line.size() && (quoted || !is_space(line[i]))) {
            size_t slashes = 0;
            while (i < line.size() && line[i] == L'\\') {
                ++slashes;
                ++i;
            }
            if (i >= line.size() || line[i] != L'"') { // backslashes are plain unless a quote follows
                arg.append(slashes, L'\\');
                if (slashes == 0) {
                    arg += line[i++];
                }
                continue;
            }
            arg.append(slashes / 2, L'\\');
            ++i;
            if (slashes % 2 != 0) {
                arg += L'"';
            } else if (quoted && i < line.size() && line[i] == L'"') { // "" inside quotes: a quote, and
                arg += L'"';                                           // the quotes end
                ++i;
                quoted = false;
            } else {
                quoted = !quoted;
            }
        }
        args.push_back(arg);
    }
}

std::vector<std::wstring> mod_arguments(std::wstring_view command_line) {
    constexpr std::wstring_view kOption = L"-mod=";
    std::vector<std::wstring> mods;
    std::vector<std::wstring> args = split_command_line(command_line);
    for (size_t i = 1; i < args.size(); ++i) {
        if (_wcsnicmp(args[i].c_str(), kOption.data(), kOption.size()) == 0) {
            mods.push_back(args[i].substr(kOption.size()));
        }
    }
    return mods;
}

bool read_mod_entries(const std::wstring& game_dir, const std::wstring& mod_file, ModEntries& out) {
    std::wstring file = mod_file;
    std::replace(file.begin(), file.end(), L'/', L'\\');
    bool absolute = file.size() > 1 && (file[1] == L':' || file[0] == L'\\');
    std::ifstream in(absolute ? file : game_dir + L"\\" + file);
    if (!in) {
        return false;
    }
    std::string line;
    while (std::getline(in, line)) {
        std::string_view text = trim(strip_comment(line));
        size_t eq = text.find('=');
        if (eq == std::string_view::npos) {
            continue;
        }
        std::string_view value = trim(text.substr(eq + 1));
        if (value.size() >= 2 && value.front() == '"' && value.back() == '"') {
            value = value.substr(1, value.size() - 2);
        }
        out.emplace_back(trim(text.substr(0, eq)), value);
    }
    return true;
}

} // namespace tgl
