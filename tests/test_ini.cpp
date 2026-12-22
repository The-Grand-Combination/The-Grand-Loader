#include <fstream>
#include <sstream>

#include "tgl/support/ini.h"

#include "features/multiplayer/build_settings.h"
#include "test.h"

namespace {

struct Config {
    bool on = false;
    int count = 5;
    std::string names;
};

constexpr tgl::ini::Key<Config> kKeys[] = {
    {"on", &Config::on, nullptr},
    {"count", nullptr, &Config::count, 0, 10},
    {"names", nullptr, nullptr, 0, 0, &Config::names},
};

std::map<std::string, std::string> settings(const std::string& text) {
    std::istringstream in(text);
    return cp::features::shared_settings(in);
}

}  // namespace

TEST(ini_reads_values) {
    Config c;
    for (const char* line : {"; on = 0", "# on = 0", "[section]", "", "on = 1 ; note", "\tcount=7\r",
                             "names = europe; asia # x"}) {
        tgl::ini::apply_line(line, kKeys, c);
    }
    CHECK(c.on);
    CHECK(c.count == 7);
    CHECK(c.names == "europe; asia");
    CHECK(take_log().empty());
}

TEST(ini_reports_bad_lines) {
    Config c;
    tgl::ini::apply_line("count = 99", kKeys, c);
    CHECK(c.count == 10);
    CHECK(take_log() == "config: count: 99 out of range, clamped to 10\n");
    tgl::ini::apply_line("count = many", kKeys, c);
    CHECK(c.count == 10);
    CHECK(take_log() == "config: count = 'many' is not a number, default kept\n");
    tgl::ini::apply_line("other = 1", kKeys, c);
    CHECK(take_log() == "config: unknown key 'other' ignored\n");
    tgl::ini::apply_line("on", kKeys, c);
    CHECK(take_log() == "config: unknown key 'on' ignored\n");
}

TEST(ini_logs_every_key) {
    Config c;
    c.names = std::string(1200, 'x');  // longer than one kilobyte: must not be cut
    tgl::ini::log_config(kKeys, c);
    CHECK(take_log() == "config: on=0 count=5 names=" + c.names + "\n");
}

TEST(shared_settings_ignore_comments) {
    auto plain = settings("treaty = 1\nname = europe\n");
    CHECK(plain.size() == 2);
    CHECK(settings("; treaty = 0 is off\r\ntreaty = 1 ; note\r\n# x = 1\r\nname=europe # note\r\n") == plain);
    CHECK(settings("treaty = 0\nname = europe\n") != plain);
}

TEST(shared_settings_leave_local_keys_out) {
    CHECK(settings("join_port = 1\ntreaty_log = 1\ntick_profiler = 2\ncull_cb_profiling = 1\n").empty());
}

TEST(shipped_inis_have_no_comment_settings) {
    for (const char* file : {"/patch/mod/performance_patch/performance_patch.ini",
                             "/script_extender/mod/script_extender/script_extender.ini"}) {
        std::ifstream in(std::string(REPOSITORY_DIR) + file);
        auto all = cp::features::shared_settings(in);
        CHECK(!all.empty());
        for (const auto& [key, value] : all) {
            CHECK(key.find_first_of("; #") == std::string::npos);
        }
    }
}
