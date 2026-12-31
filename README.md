# The Grand Loader & Victoria II Performance and Stability Patch

Runtime patches for Victoria II 3.04.

- **The Grand Loader**: a plugin loader (`dinput8.dll`).
- **Victoria II Performance Patch**: a plugin that makes the game faster without changing behavior.
- **Script Extender**: a plugin with new script keywords and other new features.
- **Other Mods**: Direct Immigration and the Treaty System, two mods that use the Script Extender.

Don't forget to join our [discord server](https://discord.gg/xuDjNrmpFR).

## Install

1. From the release, download **TGL + Performance Patch and Script Extender** (`the-grand-loader-<version>.zip`) and, if
   you want them, the **Other Mods** (`the-grand-loader-other-mods-<version>.zip`). The second needs the first.
2. Extract them into the game folder, next to `v2game.exe`. They already have the right layout (`dinput8.dll` and `mod/`).
   To check that they were built from this repository's code: [docs/Contributing.md](docs/Contributing.md#checking-a-release-against-the-source).
3. In the launcher, tick what you want, next to any mod:

| in the launcher | zip | what it does |
|---|---|---|
| Performance Patch | TGL | speed, multiplayer sync, crash guards |
| Script Extender | TGL | the new script keywords and map modes |
| Script Extender - Direct Immigration | Other Mods | the Direct Immigration window in the province view |
| Script Extender - Treaty System | Other Mods | peacetime treaties in the diplomacy view |

**Playing TGC?** You do not need the Other Mods, nor to tick any of these: TGC loads both plugins, turns the
Treaty System on by itself and comes with its own Direct Immigration entry. Those above are for other mods.

The two in Other Mods load the Script Extender themselves.
To put any of this inside your own mod, see [script_extender/README.md](script_extender/README.md#in-your-own-mod).

To uninstall, delete `dinput8.dll` and, in `mod/`, `performance_patch*`, `script_extender*`, `se_direct_immigration*`
and `se_treaty*`.

Settings are in `mod/performance_patch/performance_patch.ini`, with one line explaining each option. Each launch writes
`the_grand_loader.log` next to `v2game.exe` (a second instance running from the same folder writes `the_grand_loader.<pid>.log`).

## Features

### Script Extender

How to use each one: [script_extender/README.md](script_extender/README.md#features).

#### Triggers

| trigger | type | scope | true when |
|---|---|---|---|
| `has_province_flag` | Broken in base game | province | the province has the flag |
| `has_empty_non_sea_adjacent_province` | New | province | a neighbour is unowned land |
| `total_and_vassal_num_of_ports` | New | country | the country and its subjects have that many ports |
| `has_global_flag = script_extender_loaded` | New | any | [the Script Extender is running](script_extender/README.md#warning-players-who-do-not-have-it) |

#### Effects

| effect | type | what it does |
|---|---|---|
| `change_flag` | New | changes the country's flag |
| `change_country_name` | New | changes the country's name and adjective |
| `dismantle`, `dismantled_by` (and `_gw`) | New | forced treaty on the loser of a war (Treaty System) |

#### Modifiers

| modifier | type | what it does |
|---|---|---|
| `rich_income_modifier` | Broken in base game | scales the income of rich pops |
| `middle_income_modifier` | Broken in base game | scales the income of middle pops |
| `poor_income_modifier` | Broken in base game | scales the income of poor pops |

#### Other script and mod files

| what | type | where | what it does |
|---|---|---|---|
| `po_demand_province` | New | `common/cb_types.txt` | war goal for one province |
| `is_treaty_cb`, `po_partition` | New | `common/cb_types.txt` | treaty terms (Treaty System) |
| `background` | New | events | background image of the event window |
| `goto_province_button` | Broken in base game | `event_province_window.gui` | button that goes to the event's province and selects it |
| `minor` | New | events | small notice that does not pause and answers itself after 30 seconds |
| `buildings_ai.txt` | New | `common/` | the AI builds the mod's province buildings |
| `colonial = 3` | New | `history/provinces` | [claimed land](script_extender/README.md#claimed-land), off by default |

#### In game

| what | type | what it does |
|---|---|---|
| Building map mode | New | shows every province building, one at a time |
| Upgrade everywhere | New | Ctrl+Shift+click on Expand builds across the country |
| Vassal colours | New | subjects drawn as a shade of their overlord |
| Colonial colours | New | colonies paler than states, off by default |
| [Direct Immigration](script_extender/submods/se_direct_immigration/README.md) | New | attract or send away pops by province (Other Mods) |
| [Treaty System](script_extender/submods/se_treaty/README.md) | New | peacetime treaties (Other Mods) |

### Performance Patch

The main options; each links to its page. Full list: [docs/README.md](docs/README.md).

#### Optimizations

| what | details |
|---|---|
| No waiting on the network every frame | [`skip_network_wait`](docs/skip-network-wait.md) |
| AI decisions and events on several CPU cores | [`parallel_decisions`](docs/parallel-decisions.md), [`parallel_events`](docs/parallel-events.md) |
| AI skips decisions and CBs that cannot pass | [`cull_decision_checks`](docs/cull-decision-checks.md), [`cull_cb_checks`](docs/cull-cb-checks.md) |
| Faster AI turns | [`fast_ai_target_scan`](docs/fast-ai-target-scan.md), [`fast_ai_queue`](docs/fast-ai-queue.md) |
| Faster goods and loans | [`fast_goods_pools`](docs/fast-goods-pools.md), [`fast_lender_sort`](docs/fast-lender-sort.md), [`fast_lender_search`](docs/fast-lender-search.md) |
| Faster region conditions | [`fast_region_scopes`](docs/fast-region-scopes.md) |
| Better use of the CPU cache | [`prefetch_pops`](docs/prefetch-pops.md), [`prefetch_relations`](docs/prefetch-relations.md), [`prefetch_ai_relations`](docs/prefetch-ai-relations.md) |
| Thread count of the game's scheduler | [`engine_worker_threads`](docs/engine-worker-threads.md) |
| Less memory for flags | [`compress_flag_cache`](docs/compress-flag-cache.md), [`share_flag_atlases`](docs/share-flag-atlases.md) |
| Up to 4 GB of memory | [`large_address_aware`](docs/large-address-aware.md) |

#### Interface

| what | details |
|---|---|
| Message popups close by themselves after 30 seconds, or on a right click | [`notice_popup_seconds`](docs/notice-popup-seconds.md) |
| Message popups of one size, if the mod sets one | [`notice_popup_size`](docs/notice-popup-size.md) |
| Message settings that come with the mod | [`mod_message_settings`](docs/mod-message-settings.md) |
| Event pictures of any smaller size | [`fix_event_picture_size`](docs/fix-event-picture-size.md) |
| Borderless fullscreen | [`borderless_fullscreen`](docs/borderless-fullscreen.md) |
| Paste, last address and port in the join dialog | [`clipboard_paste`](docs/clipboard-paste.md), [`save_last_ip`](docs/save-last-ip.md), [`join_port`](docs/join-port.md) |

#### Stability

| what | details |
|---|---|
| Production view crash | [`fix_supply_crash`](docs/fix-supply-crash.md) |
| Technology window crash | [`fix_tech_window_crash`](docs/fix-tech-window-crash.md) |
| AI unit scan crash | [`fix_missing_state_crash`](docs/fix-missing-state-crash.md) |
| Effects with a missing modifier | [`fix_missing_modifier`](docs/fix-missing-modifier.md) |
| Ghost armies and fleets removed \* | [`fix_ghost_units`](docs/fix-ghost-units.md) |
| Migrants keep their culture \* | [`fix_migrant_culture`](docs/fix-migrant-culture.md) |
| AI invades by sea with brigades smaller than 3000 men \* | [`fix_ai_brigade_size`](docs/fix-ai-brigade-size.md) |
| Fewer multiplayer desyncs | [`sync_world_rng`](docs/sync-world-rng.md), [`pin_fpu`](docs/pin-fpu.md) |
| Desyncs detected, realigned and explained | [`state_checksum`](docs/state-checksum.md), [`fix_rng_resync`](docs/fix-rng-resync.md), [`oos_log`](docs/oos-log.md), [`oos_notice`](docs/oos-notice.md) |
| Players with other files or settings refused | [`build_checksum`](docs/build-checksum.md) |

\* Changes the results of the game. In multiplayer, every player needs the same settings.

## Contributing

Building, code layout, rules and releases: [docs/Contributing.md](docs/Contributing.md).

## License

[MIT](LICENSE): use, change and redistribute it, in your own mod too, as long as you keep the copyright notice and
the license text with it. It covers this project's own work, not Victoria II: the game, and anything here taken from
it (such as the decompiled excerpts in `docs/re/raw/`), belongs to its owners.
