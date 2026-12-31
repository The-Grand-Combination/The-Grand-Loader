#include "features/multiplayer/build_settings.h"

#include <cstring>

#include "tgl/support/ini.h"

namespace cp::features {

namespace {

// Options that change nothing the other machines compute: display, input, the network wait, logs.
const char* const kLocalKeys[] = {
    // Performance Patch
    "skip_network_wait",
    "engine_worker_threads",
    "background_sleep_ms",
    "mp_host_wait_days",
    "oos_notice",
    "borderless_fullscreen",
    "fix_edge_scroll",
    "edge_scroll_lock",
    "clipboard_paste",
    "save_last_ip",
    "join_port",
    "chat_line_seconds",
    "notice_popup_seconds",
    "notice_popup_size",
    "mod_message_settings",
    "fix_civilization_progress_text",
    "fix_event_picture_size",
    "compress_flag_cache",
    "share_flag_atlases",
    "large_address_aware",
    "oos_test_button",
    // Script Extender
    "building_map_mode",
    "vassal_map_color",
    "vassal_map_color_own",
    "event_background",
    "event_goto_province",
    "event_minor",
    "event_minor_seconds",
    "colonial_map_color",
    "colonial_map_color_colony",
    "colonial_map_color_protectorate",
    "colonial_map_color_claimed",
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

}  // namespace

std::map<std::string, std::string> shared_settings(std::istream& ini) {
    std::map<std::string, std::string> settings;
    std::string raw;
    while (std::getline(ini, raw)) {
        tgl::ini::Line line;
        if (!tgl::ini::parse_line(raw, line) || !line.has_value || local_key(std::string(line.key))) {
            continue;
        }
        settings[std::string(line.key)] = tgl::ini::canonical(line.value);
    }
    return settings;
}

}  // namespace cp::features
