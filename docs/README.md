# Victoria II Performance Patch: how each optimisation works

One page per option of `mod/performance_patch/performance_patch.ini`, each with its Source, Why and How. Unless a page says
otherwise, an optimisation gives **the same results** as the unpatched game. Timings:
[timings.md](timings.md).

## Speed

| option | what it does |
|---|---|
| [`skip_network_wait`](skip-network-wait.md) | stops blocking up to 15–35 ms per frame waiting for network packets, also in single player |
| [`cull_decision_checks`](cull-decision-checks.md) | gives each AI country a decision list without the decisions that cannot pass for it |
| [`cull_cb_checks`](cull-cb-checks.md) | skips the AI's casus belli checks that an attacker-only condition already ruled out |
| [`prefetch_relations`](prefetch-relations.md) | prefetches country-pair data before the daily scans that read it |
| [`prefetch_pops`](prefetch-pops.md) | prefetches pops before the daily loops that walk them |
| [`prefetch_ai_relations`](prefetch-ai-relations.md) | prefetches relation data before each AI country's daily target scan |
| [`fast_goods_pools`](fast-goods-pools.md) | the economy's goods arithmetic visits only the goods a pool holds |
| [`fast_lender_sort`](fast-lender-sort.md) | orders the lenders of a loan with each bank read once |
| [`fast_lender_search`](fast-lender-search.md) | works out what a country can borrow without reading its relation with every other one |
| [`fast_ai_target_scan`](fast-ai-target-scan.md) | the AI's daily target scan finds its wars without reading its relation with every other country |
| [`fast_region_scopes`](fast-region-scopes.md) | conditions on the owners of a whole-map region ask each country once |
| [`fast_ai_queue`](fast-ai-queue.md) | at max speed, finishes the AI's daily work in one frame instead of 20 ms per frame |
| [`parallel_decisions`](parallel-decisions.md) | evaluates the AI's daily decision checks on worker threads |
| [`parallel_events`](parallel-events.md) | evaluates the daily event scan's triggers on worker threads |
| [`engine_worker_threads`](engine-worker-threads.md) | thread count of the game's own TBB scheduler |
| [`background_sleep_ms`](background-sleep-ms.md) | shortens the 100 ms per-frame sleep of a fullscreen game whose render device is lost (alt-tabbed), so a multiplayer client in the background keeps up |

## Multiplayer

Every player of a game must use the same values.

| option | what it does |
|---|---|
| [`state_checksum`](state-checksum.md) | adds hashes of the game state to the daily sync check, so a desync is reported the day it happens |
| [`build_checksum`](build-checksum.md) | the game's checksum (menu and lobby) also covers the plugin DLLs and their settings, so a player with other plugin files is refused and told which options differ |
| [`oos_log`](oos-log.md) | names the element of the sync check that differed, in `the_grand_loader.log` |
| [`pin_fpu`, `fpu_precision`](pin-fpu.md) | fixes the floating-point control registers at every load and tick, so all machines compute alike |
| [`fix_rng_resync`](fix-rng-resync.md) | on a sync mismatch, realigns the random generator to the host's position instead of restarting it |
| [`sync_world_rng`](sync-world-rng.md) | takes the AI's daily roll from the shared random generator instead of the world's clock-seeded one |
| [`mp_host_wait_days`](mp-host-wait-days.md) | off by default: the host waits for the slowest player instead of running ahead; suspended while a player is at war |
| [`oos_notice`](oos-notice.md) | a recovered out-of-sync is announced in the chat, like the lag warning, instead of the dialog and pause; a real one says what differs |

## Crash prevention and Stability

Guards for crashes of the unpatched game; a game that would not have crashed is unchanged.

| option | what it does |
|---|---|
| [`fix_supply_crash`](fix-supply-crash.md) | production view of a country with a factory whose production type has no local-supply source |
| [`fix_tech_window_crash`](fix-tech-window-crash.md) | technology window with an invention that has no status object |
| [`fix_missing_modifier`](fix-missing-modifier.md) | add/remove modifier effects that name a modifier that does not exist: empty tooltip, no effect, name logged |
| [`fix_missing_state_crash`](fix-missing-state-crash.md) | AI scan over a unit in a province without an owner, which has no state object |
| [`fix_ghost_units`](fix-ghost-units.md) | armies and fleets of a country left without provinces by a secession, release or province transfer are deleted (annexation already does it); rebels kept. Changes results where vanilla leaves ghosts: same value for all players |
| [`fix_migrant_culture`](fix-migrant-culture.md) | migrants keep their culture where none of their own lives, instead of joining a related culture. Changes results: same value for all players |
| [`fix_ai_brigade_size`](fix-ai-brigade-size.md) | the AI counts the men of a brigade by the `max_strength` of its type, not as 3000: with smaller brigades it never invaded by sea. Changes results only with another `max_strength`: same value for all players |
| [`borderless_fullscreen`](borderless-fullscreen.md) | borderless window at the monitor's size instead of exclusive fullscreen: no device loss on alt-tab |
| [`fix_edge_scroll`](fix-edge-scroll.md) | the map edge-scrolls only with the cursor inside the focused game window; correct mouse position in a window |
| [`edge_scroll_lock`](fix-edge-scroll.md) | holds the cursor in the game view until pushed past an edge (mouse counts, 0 = off) |

## Interface

| option | what it does |
|---|---|
| [`clipboard_paste`](clipboard-paste.md) | Ctrl+V types the clipboard text into text fields, such as the IP in the join dialog |
| [`save_last_ip`](save-last-ip.md) | saves the join address to `settings.txt`, so the join dialog starts with it next time |
| [`join_port`](join-port.md) | the join dialog accepts `address:port`, for tunnels like playit whose public port is not 1638 |
| [`chat_line_seconds`](chat-line-seconds.md) | how long a chat line stays (vanilla 60 s), the "lagging behind" warning included |
| [`mod_message_settings`](mod-message-settings.md) | the message settings a mod ships replace the player's saved ones, once per version |
| [`notice_popup_size`](notice-popup-size.md) | message popups all have the height the mod sets in its `.gui` files; a right click closes one |
| [`notice_popup_seconds`](notice-popup-seconds.md) | message popups (diplomacy, events of other countries, battles that start) close after 30 s of unpaused game, or on a right click |
| [`fix_civilization_progress_text`](fix-civilization-progress-text.md) | the tooltip of the condition `civilization_progress` shows the percentage the script asks for |
| [`fix_event_picture_size`](fix-event-picture-size.md) | an event picture smaller than 521 x 203 is shown at its own size, not cut and stretched: for province events |

## Memory

| option | what it does |
|---|---|
| [`compress_flag_cache`](compress-flag-cache.md) | keeps the flag atlases compressed (DXT1): ~8× less memory each |
| [`share_flag_atlases`](share-flag-atlases.md) | governments with the same flag type share one flag atlas instead of a copy each |
| [`large_address_aware`](large-address-aware.md) | adds the 4 GB flag to a `v2game.exe` that lacks it, for the next start; the Steam one has it |

## Diagnostics

All off by default. Profilers and the yearly timing line: [profilers/](profilers/README.md).

| option | what it does |
|---|---|
| [`tick_profiler`](profilers/tick-profiler.md) | daily tick timing table in the log every 30 days; 1–5 = level of detail |
| [`sample_profiler`](profilers/sample-profiler.md) | samples the game thread every N ms into `performance_patch_samples.tsv` |
| [`decision_profiling`](profilers/decision-profiling.md) | cost of each decision in `performance_patch_decisions.log` every 30 days; turns `parallel_decisions` off |
| [`condition_profiler`](profilers/condition-profiler.md) | which condition ends each decision, event, pop and CB block, and the best order; one `.tsv` per N game years; turns `parallel_decisions` and `parallel_events` off |
| [`cull_cb_profiling`](profilers/cull-cb-profiling.md) | casus belli check counts and times every 30 days (needs `cull_cb_checks = 1`) |
| [`oos_test_button`](profilers/oos-test-button.md) | a "Force OOS" button and Ctrl+Shift+O, to test what happens on an out-of-sync |
| [`network_log`](profilers/network-log.md) | logs connections, disconnections and silences over two seconds |

Reverse engineering behind all of this: [re/README.md](re/README.md). Known debt and settled review points:
[technical_debt_and_non_issues.md](technical_debt_and_non_issues.md).
