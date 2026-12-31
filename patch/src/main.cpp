#include <windows.h>

#include "tgl/plugin_api.h"
#include "tgl/support/cpu_info.h"

#include "config.h"
#include "crash_log.h"
#include "features/interface/chat_lines.h"
#include "features/interface/civ_progress_text.h"
#include "features/interface/clipboard_paste.h"
#include "features/interface/event_picture.h"
#include "features/interface/join_port.h"
#include "features/interface/last_ip.h"
#include "features/interface/mod_message_settings.h"
#include "features/interface/notice_popups.h"
#include "features/memory/flag_atlas_share.h"
#include "features/memory/flag_cache.h"
#include "features/memory/large_address.h"
#include "features/multiplayer/build_checksum.h"
#include "features/multiplayer/fpu_pin.h"
#include "features/multiplayer/host_wait.h"
#include "features/multiplayer/net_log.h"
#include "features/multiplayer/oos_log.h"
#include "features/multiplayer/oos_notice.h"
#include "features/multiplayer/oos_test.h"
#include "features/multiplayer/state_checksum.h"
#include "features/multiplayer/sync_check.h"
#include "features/multiplayer/world_rng.h"
#include "features/performance/ai_queue.h"
#include "features/performance/ai_target_scan.h"
#include "features/performance/background_sleep.h"
#include "features/performance/cb_cull.h"
#include "features/performance/country_prepass.h"
#include "features/performance/decision_cull.h"
#include "features/performance/events_parallel.h"
#include "features/performance/goods_pools.h"
#include "features/performance/lender_search.h"
#include "features/performance/lender_sort.h"
#include "features/performance/network_wait.h"
#include "features/performance/pops_prefetch.h"
#include "features/performance/region_scopes.h"
#include "features/performance/relations_prefetch.h"
#include "features/performance/worker_threads.h"
#include "features/profilers/condition_profiler.h"
#include "features/profilers/sample_profiler.h"
#include "features/profilers/tick_profiler.h"
#include "features/profilers/year_timer.h"
#include "features/stability/brigade_size.h"
#include "features/stability/ghost_units.h"
#include "features/stability/migrant_culture.h"
#include "features/stability/modifier_guard.h"
#include "features/stability/state_guard.h"
#include "features/stability/supply_guard.h"
#include "features/stability/tech_window_guard.h"
#include "features/stability/window_mode.h"
#include "hooks/memory.h"
#include "log.h"
#include "parallel/trigger_locks.h"

extern "C" __declspec(dllexport) int TGL_PluginInit(const TGL_HostApi* host) {
    if (!host || host->api_version != TGL_PLUGIN_API_VERSION || host->struct_size < sizeof(TGL_HostApi)) {
        return 1;
    }
    tgl::set_host(host);
    cp::Config config = cp::load_config(host->config_file);
    cp::features::install_large_address(config);  // needs no address of the game: any exe
    if (host->exe_size < cp::hooks::kListingImageSize) {
        cp::logf("v2game.exe is not the 3.04 one (image of 0x%X bytes); nothing is patched", host->exe_size);
        return 1;
    }
    cp::hooks::set_exe_base(host->exe_base);
    cp::logf("Victoria II Performance Patch %s", PERFORMANCE_PATCH_VERSION);

    tgl::CpuInfo cpu = tgl::read_cpu_info();
    cp::logf("cpu: %s, %d cores, %d logical processors, L3 %d x %u KB", cpu.name.c_str(), cpu.cores, cpu.logical,
             cpu.l3_count, static_cast<unsigned>(cpu.l3_bytes / 1024));

    cp::install_crash_log();
    if (config.condition_profiler > 0) {
        // Each condition is asked once, where the game asks it.
        config.parallel_decisions = config.parallel_events = 0;
    }

    // The order matters where two features hook the same call site: tick_profiler after cb_cull and
    // before ai_queue, decision_cull, events_parallel and state_checksum, which chain to (or refuse)
    // what it put there. ai_queue before decision_cull: parallel_decisions (resolved inside
    // install_decision_cull) needs fast_ai_queue's site taken (ai_queue_installed()), not just the
    // option on; the AI_FrameUpdate call (0x006557C4) is shared with tick_profiler level 3 only.
    // Moving a line means checking the call sites both features touch.
    cp::features::install_worker_threads(config);
    cp::features::install_cb_cull(config);
    cp::features::install_tick_profiler(config);
    cp::features::install_ai_queue(config);
    cp::parallel::install_trigger_locks(config);  // before the two features that evaluate triggers on workers
    cp::features::install_decision_cull(config);
    cp::features::install_condition_profiler(config);  // its hourly tick after decision_cull's (see the header)
    cp::features::install_year_timer();
    cp::features::install_sample_profiler(config);
    cp::features::install_network_wait(config);
    cp::features::install_background_sleep(config);
    cp::features::install_lender_search(config);  // before the prefetch of the same scan, which it replaces
    cp::features::install_relations_prefetch(config);
    cp::features::install_ai_target_scan(config);  // same: before the prefetch it replaces
    cp::features::install_ai_relations_prefetch(config);
    cp::features::install_pops_prefetch(config);
    cp::features::install_goods_pools(config);
    cp::features::install_lender_sort(config);
    cp::features::install_region_scopes(config);
    cp::features::install_flag_cache(config);
    cp::features::install_flag_atlas_share(config);
    cp::features::install_events_parallel(config);
    cp::features::install_country_prepass(config);

    // Multiplayer. oos_notice is called by sync_check; both, and oos_test, use world+0xBA8.
    cp::features::install_state_checksum(config);
    cp::features::install_build_checksum(config);
    cp::features::install_oos_log(config);
    cp::features::install_oos_notice(config);
    cp::features::install_sync_check(config);
    cp::features::install_world_rng(config);
    cp::features::install_host_wait(config);
    cp::features::install_fpu_pin(config);
    cp::features::install_net_log(config);
    cp::features::install_oos_test(config);

    // Crash prevention.
    cp::features::install_supply_guard(config);
    cp::features::install_tech_window_guard(config);
    cp::features::install_modifier_guard(config);
    cp::features::install_state_guard(config);
    cp::features::install_ghost_units(
        config);  // chains onto the CALL DayTick after state_checksum: runs first
    cp::features::install_migrant_culture(config);
    cp::features::install_ai_brigade_size(config);
    cp::features::install_borderless_fullscreen(config);
    cp::features::install_edge_scroll_fix(config);

    // Interface.
    cp::features::install_clipboard_paste(config);
    cp::features::install_last_ip(config);
    cp::features::install_join_port(config);
    cp::features::install_chat_lines(config);
    cp::features::install_notice_popups(config);
    cp::features::install_mod_message_settings(config);
    cp::features::install_civ_progress_text(config);
    cp::features::install_event_picture(config);
    tgl::log_off_summary();
    return 0;
}
