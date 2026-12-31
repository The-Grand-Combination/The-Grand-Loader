#include "config.h"

#include "tgl/support/ini.h"

namespace cp {

namespace {

// Every ini key, in the order of Config. `flag` keys take 0/1, `value` keys an integer.
constexpr tgl::ini::Key<Config> kKeys[] = {
    {"engine_worker_threads", nullptr, &Config::engine_worker_threads},
    {"cull_cb_checks", &Config::cull_cb_checks, nullptr},
    {"cull_cb_profiling", &Config::cull_cb_profiling, nullptr},
    {"tick_profiler", nullptr, &Config::tick_profiler},
    {"cull_decision_checks", &Config::cull_decision_checks, nullptr},
    {"decision_profiling", &Config::decision_profiling, nullptr},
    {"condition_profiler", nullptr, &Config::condition_profiler},
    {"sample_profiler", nullptr, &Config::sample_profiler},
    {"skip_network_wait", &Config::skip_network_wait, nullptr},
    {"prefetch_relations", &Config::prefetch_relations, nullptr},
    {"prefetch_pops", &Config::prefetch_pops, nullptr},
    {"prefetch_ai_relations", &Config::prefetch_ai_relations, nullptr},
    {"fast_goods_pools", &Config::fast_goods_pools, nullptr},
    {"fast_lender_sort", &Config::fast_lender_sort, nullptr},
    {"fast_lender_search", &Config::fast_lender_search, nullptr},
    {"fast_ai_target_scan", &Config::fast_ai_target_scan, nullptr},
    {"fast_region_scopes", &Config::fast_region_scopes, nullptr},
    {"compress_flag_cache", &Config::compress_flag_cache, nullptr},
    {"large_address_aware", &Config::large_address_aware, nullptr},
    {"share_flag_atlases", &Config::share_flag_atlases, nullptr},
    {"fast_ai_queue", &Config::fast_ai_queue, nullptr},
    {"parallel_decisions", nullptr, &Config::parallel_decisions},
    {"parallel_events", nullptr, &Config::parallel_events},
    {"state_checksum", &Config::state_checksum, nullptr},
    {"build_checksum", &Config::build_checksum, nullptr},
    {"oos_log", &Config::oos_log, nullptr},
    {"pin_fpu", &Config::pin_fpu, nullptr},
    {"fpu_precision", nullptr, &Config::fpu_precision},
    {"oos_test_button", &Config::oos_test_button, nullptr},
    {"fix_rng_resync", &Config::fix_rng_resync, nullptr},
    {"sync_world_rng", &Config::sync_world_rng, nullptr},
    {"mp_host_wait_days", nullptr, &Config::mp_host_wait_days},
    {"background_sleep_ms", nullptr, &Config::background_sleep_ms},
    {"fix_supply_crash", &Config::fix_supply_crash, nullptr},
    {"fix_tech_window_crash", &Config::fix_tech_window_crash, nullptr},
    {"fix_missing_modifier", &Config::fix_missing_modifier, nullptr},
    {"fix_missing_state_crash", &Config::fix_missing_state_crash, nullptr},
    {"fix_ghost_units", &Config::fix_ghost_units, nullptr},
    {"fix_migrant_culture", &Config::fix_migrant_culture, nullptr},
    {"fix_ai_brigade_size", &Config::fix_ai_brigade_size, nullptr},
    {"borderless_fullscreen", &Config::borderless_fullscreen, nullptr},
    {"fix_edge_scroll", &Config::fix_edge_scroll, nullptr},
    {"edge_scroll_lock", nullptr, &Config::edge_scroll_lock},
    {"clipboard_paste", &Config::clipboard_paste, nullptr},
    {"save_last_ip", &Config::save_last_ip, nullptr},
    {"join_port", &Config::join_port, nullptr},
    {"network_log", &Config::network_log, nullptr},
    {"oos_notice", &Config::oos_notice, nullptr},
    {"chat_line_seconds", nullptr, &Config::chat_line_seconds},
    {"notice_popup_seconds", nullptr, &Config::notice_popup_seconds},
    {"notice_popup_size", &Config::notice_popup_size, nullptr},
    {"mod_message_settings", &Config::mod_message_settings, nullptr},
    {"fix_civilization_progress_text", &Config::fix_civilization_progress_text, nullptr},
    {"fix_event_picture_size", &Config::fix_event_picture_size, nullptr},
};

}  // namespace

Config load_config(const std::wstring& config_file) {
    Config config;
    tgl::ini::load(config_file, kKeys, config);
    tgl::ini::log_config(kKeys, config);
    return config;
}

}  // namespace cp
