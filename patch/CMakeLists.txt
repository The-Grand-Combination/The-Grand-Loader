# performance_patch: the Victoria II Performance Patch, a plugin for The Grand Loader. It has its
# own zip, which needs the loader installed.
project(performance_patch LANGUAGES CXX)

add_library(performance_patch SHARED
    src/main.cpp
    src/config.cpp
    src/crash_log.cpp
    src/hooks/iat.cpp
    src/hooks/hourly_tick.cpp
    src/features/profilers/year_timer.cpp
    src/features/performance/worker_threads.cpp
    src/features/performance/cb_cull.cpp
    src/features/profilers/tick_profiler.cpp
    src/features/performance/decision_cull.cpp
    src/features/performance/decision_parallel.cpp
    src/features/performance/decision_profiling.cpp
    src/features/profilers/sample_profiler.cpp
    src/features/profilers/condition_order.cpp
    src/features/profilers/condition_probes.cpp
    src/features/profilers/condition_profiler.cpp
    src/features/profilers/condition_report.cpp
    src/features/performance/network_wait.cpp
    src/features/performance/relations_prefetch.cpp
    src/features/performance/pops_prefetch.cpp
    src/features/performance/goods_pool_loops.cpp
    src/features/performance/goods_pools.cpp
    src/features/performance/lender_order.cpp
    src/features/performance/lender_sort.cpp
    src/features/performance/lender_search.cpp
    src/features/performance/enemy_list.cpp
    src/features/performance/ai_target_scan.cpp
    src/features/performance/region_scopes.cpp
    src/features/memory/exe_header.cpp
    src/features/memory/large_address.cpp
    src/features/memory/flag_cache.cpp
    src/features/memory/flag_atlas_share.cpp
    src/features/performance/ai_queue.cpp
    src/features/performance/events_parallel.cpp
    src/features/performance/country_prepass.cpp
    src/features/multiplayer/state_checksum.cpp
    src/features/multiplayer/build_check.cpp
    src/features/multiplayer/build_manifest.cpp
    src/features/multiplayer/build_report.cpp
    src/features/multiplayer/build_settings.cpp
    src/features/multiplayer/oos_episode.cpp
    src/features/multiplayer/build_checksum.cpp
    src/features/multiplayer/oos_log.cpp
    src/features/multiplayer/fpu_pin.cpp
    src/features/multiplayer/oos_test.cpp
    src/features/multiplayer/sync_check.cpp
    src/features/multiplayer/world_rng.cpp
    src/features/multiplayer/host_wait.cpp
    src/features/multiplayer/net_log.cpp
    src/features/multiplayer/oos_notice.cpp
    src/features/interface/chat_lines.cpp
    src/game/window.cpp
    src/features/performance/background_sleep.cpp
    src/features/stability/supply_guard.cpp
    src/features/stability/tech_window_guard.cpp
    src/features/stability/window_mode.cpp
    src/features/stability/modifier_guard.cpp
    src/features/stability/state_guard.cpp
    src/features/stability/ghost_units.cpp
    src/features/stability/migrant_culture.cpp
    src/features/stability/brigade_size.cpp
    src/features/interface/clipboard_paste.cpp
    src/features/interface/last_ip.cpp
    src/features/interface/mod_message_settings.cpp
    src/features/interface/mod_message_settings/version.cpp
    src/features/interface/notice_popups.cpp
    src/features/interface/notice_popups/cut_text.cpp
    src/features/interface/notice_popups/one_size.cpp
    src/features/interface/notice_popups/window.cpp
    src/features/interface/civ_progress_text.cpp
    src/features/interface/event_picture.cpp
    src/features/interface/join_port.cpp
    src/parallel/worker_pool.cpp
    src/parallel/trigger_locks.cpp
)

target_include_directories(performance_patch PRIVATE src)
target_link_libraries(performance_patch PRIVATE tgl::support winmm psapi)
# Link map next to the DLL: sample_profiler writes our own leaves as offsets (cp+0x...), and
# docs/tools/scripts/annotate_samples.sh names them from this file.
target_link_options(performance_patch PRIVATE "/MAP:$<TARGET_FILE_DIR:performance_patch>/performance_patch.map")
# On the one file that logs it: the commit in it changes often, and the rest need not be rebuilt for that.
set_source_files_properties(src/main.cpp PROPERTIES COMPILE_DEFINITIONS "PERFORMANCE_PATCH_VERSION=\"${TGL_VERSION_LABEL}\"")
set_target_properties(performance_patch PROPERTIES PREFIX "" OUTPUT_NAME "performance_patch")

# Also in the loader's zip, so the-grand-loader-<version>.zip has the loader and both plugins (EXCLUDE_FROM_ALL:
# build/ gets the files once, from the performance_patch rules).
foreach(component IN ITEMS performance_patch loader)
    set(exclude)
    if(component STREQUAL "loader")
        set(exclude EXCLUDE_FROM_ALL)
    endif()
    install(TARGETS performance_patch RUNTIME DESTINATION mod/performance_patch COMPONENT ${component} ${exclude})
    install(FILES mod/performance_patch.mod DESTINATION mod COMPONENT ${component} ${exclude})
    install(FILES mod/performance_patch/performance_patch.ini DESTINATION mod/performance_patch
            COMPONENT ${component} ${exclude})
endforeach()
