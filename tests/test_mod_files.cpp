#include <windows.h>

#include <shellapi.h>

#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

#include "tgl/support/mod_files.h"

#include "../launcher/src/modlist.h"
#include "test.h"

namespace {

std::vector<std::wstring> shell_split(const std::wstring& line) {
    int count = 0;
    LPWSTR* argv = CommandLineToArgvW(line.c_str(), &count);
    std::vector<std::wstring> args(argv, argv + count);
    LocalFree(argv);
    return args;
}

} // namespace

TEST(command_line_is_split_as_windows_does) {
    const wchar_t* const kLines[] = {
        LR"("C:\Program Files\V2\v2game.exe" -mod=mod/TGC.mod "-mod=mod/My Mod.mod")",
        LR"(v2game.exe)",
        LR"(v2game.exe   -a	-b  )",
        LR"(v2game.exe -mod="mod/My Mod.mod" next)",
        LR"(v2game.exe a\\b c\"d "e\\" f\\\"g "h\\\"i")",
        LR"(v2game.exe "" x "a""b" y)",
        LR"(v2game.exe "unclosed quote)",
        LR"(v2game.exe trailing\\)",
    };
    for (const wchar_t* line : kLines) {
        CHECK(tgl::split_command_line(line) == shell_split(line));
    }
}

TEST(mod_arguments_in_order) {
    std::vector<std::wstring> expected{L"mod/TGC.mod", L"mod/My Mod.mod"};
    CHECK(tgl::mod_arguments(LR"(v2game.exe -mod=mod/TGC.mod -x "-MOD=mod/My Mod.mod")") == expected);
    CHECK(tgl::mod_arguments(L"v2game.exe").empty());
}

TEST(plugins_of_the_mod_files) {
    std::filesystem::path game = std::filesystem::temp_directory_path() / L"tgl_tests_game";
    std::filesystem::create_directories(game / L"mod");
    std::ofstream(game / L"mod" / L"a.mod") << "name = \"A # not a comment\"\n"
                                               "# load = \"no/no.dll\"\n"
                                               "load = \"one/one.dll\" # a comment\r\n"
                                               "load = \"mod/two/two.dll\"\n";
    std::ofstream(game / L"mod" / L"b.mod") << "load = \"one/ONE.dll\"\nload = \"\"\n";
    std::vector<tgl::PluginEntry> plugins = tgl::discover_plugins(
        game.wstring(), L"v2game.exe -mod=mod/a.mod -mod=mod/b.mod -mod=mod/missing.mod");
    std::filesystem::remove_all(game);
    CHECK(plugins.size() == 2);
    if (plugins.size() == 2) {
        CHECK(plugins[0].name == L"one");
        CHECK(plugins[0].dll == game.wstring() + L"\\mod\\one\\one.dll");
        CHECK(plugins[0].config_file == game.wstring() + L"\\mod\\one\\one.ini");
        CHECK(plugins[1].dll == game.wstring() + L"\\mod\\two\\two.dll");
    }
}
