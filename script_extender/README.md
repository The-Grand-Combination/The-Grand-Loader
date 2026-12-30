# Victoria II Script Extender

A plugin for The Grand Loader that extends the game's script (Victoria II 3.04), for any mod. Separate from the
Performance Patch: its own settings and release zip. TGC loads it by itself; with another mod, tick it in the launcher.

## Layout in the game folder

```
dinput8.dll                                The Grand Loader
mod/script_extender.mod                    its mod descriptor: load = "script_extender/script_extender.dll"
mod/script_extender/script_extender.dll    the plugin (a mod may declare it in its own .mod; loaded once)
mod/script_extender/script_extender.ini    settings
mod/script_extender/localisation/*.csv     its texts, in the game's CSV format (a mod may override a key)
```

The submods are two more entries in the launcher: `mod/se_direct_immigration.mod` and `mod/se_treaty.mod`, each with
its folder. Their source is `submods/`, and they come in the release's Other Mods zip. Both load the plugin themselves.

## In your own mod

| what | in your `.mod` | files |
|---|---|---|
| the keywords and map modes | `load = "script_extender/script_extender.dll"` | none |
| Direct Immigration | the same line | copy `interface/`, `gfx/` and `localisation/` of `mod/se_direct_immigration/` into your mod |
| the Treaty System | the same line and `script_extender = "treaty"` | none; your own `common/se_partitions.txt` and `common/ai_interests.txt` if you want |

### Warning players who do not have it

The plugin sets the global flag `script_extender_loaded` in every game it runs in, new or loaded, before the first day. It
has no setting and is never written to a save, so a save made with the plugin still warns when loaded without it. In your mod:

```
trigger = {
	ai = no
	NOT = { has_global_flag = script_extender_loaded }
}
```

A Script Extender older than this flag does not set it, so the warning also shows with an outdated one.

Details: [Direct Immigration](submods/se_direct_immigration/README.md), [Treaty System](submods/se_treaty/README.md).

## Features

| ini key | what it does |
|---|---|
| `building_map_mode` | The infrastructure map mode shows one province building at a time. Clicking its button while the mode is shown moves to the next province building of `buildings.txt`, custom types included. Only the player's provinces are coloured (port buildings: only coastal ones): blue = as high as the current technology allows; blue stripes = can be expanded there; red stripes = anything else. A level under construction counts as built. The menubar tooltip reads `SE_MAPMODE_BUILDING_TITLE` (`$MODE$ - $BUILDING$`), e.g. "Infrastructure Map Mode - Railroad". |
| `buildings_ai` | The AI builds the province buildings listed in the mod's `common/buildings_ai.txt` (the first `-mod=` folder that has it, else the game's; read on the first AI construction run). One block per building, with `chance` (rolled per run), `money` (the treasury must cover this factor of the cost) and `weight` (a `factor` / `base` block with `modifier`s and triggers, as a decision's `ai_will_do`, evaluated per owned province). Each run picks one province by weight among those where the building can be expanded and posts the same construction command the vanilla builders post, so every machine validates it; nothing is built at war, as in vanilla. The vanilla fort, naval base and railroad builders then find their building by name instead of file order, so a mod's extra type-4 building listed before the fort no longer takes the fort's place. The draws come from a generator of the plugin's own, seeded by the date, the country and the entry: the game's generators are left alone. With `buildings_ai_log = 1` (off by default) the log lists the file's entries when read, the first constructions, and every 30 days per entry the runs, the constructions posted and what the AI countries hold. |
| `country_upgrade` | Ctrl+Shift+click on a province building's Expand button expands it in every province of the player's country where the game allows it, while the treasury covers the running total (one province per state for `one_per_state` buildings). The Expand tooltip gets a line for it under vanilla's Ctrl+click line (localisation key `SE_PROVINCE_VIEW_BUILD_COUNTRY_TOOLTIP`). The clicked province's own button must be enabled, as for Ctrl+click. Multiplayer-safe: it posts the same commands as clicking each province. |
| `income_modifiers` | `rich_income_modifier`, `middle_income_modifier` and `poor_income_modifier` scale what the pops of that strata earn: artisan sales, the pay from factories and RGOs, pensions and unemployment benefit, after income tax. The country's modifiers (technologies, inventions, reforms, national value, country modifiers) count as well as the province's. Vanilla reads only the province's and applies them to the artisan's input money instead of income, so they barely do anything; that use is switched off. Changes results; integer arithmetic, the same on every machine. |
| `demand_province` | A new `cb_types.txt` keyword for mods: `po_demand_province = yes` in a CB works like `po_demand_state` (the same AI, infamy and texts), but the war-goal dialog lists the target's provinces instead of its states (`allowed_states` is checked per province, with the province in scope), and the peace treaty takes only the chosen province, and the war goal costs only that province's share of war score. The country is annexed only when that province is all it owns. Infamy is the `po_demand_state` define times the CB's `badboy_factor`, so set that factor for the smaller demand. Without the plugin the game logs the keyword as unknown and the CB has no peace option. Every player in a multiplayer game needs the plugin. |
| `event_background` | `background = "war"` in an event's body (next to `picture`) replaces the background of that event's window with `gfx/pictures/events/backgrounds/war.dds` (or `.tga`), found as the game finds a picture: in the mod first, then in the game. Nothing to declare. The sprite is stretched to the window's background, so size it for the window the event uses (country, province, `major` or `election`). Without the plugin the game logs the line as an unexpected key and shows the default background. Display only. |
| `event_goto_province` | A `guiButtonType` named `goto_province_button` in an event's window (`interface/event_province_window.gui`) moves the map to the event's province and selects it, as a click on it does. The base game has this button commented out, and never had code for it. Put it in the window with a sprite such as `GFX_button_goto` (not one with `allwaystransparent`, which takes no clicks); the event stays open. Hidden when the event has no province. |
| `event_minor`, `event_minor_seconds` | `minor = yes` in an event's body makes it a minor event: its window does not open and the game does not pause. A small notice with its title, its picture and the start of its text (without the list of immediate effects) appears above the minimap; a click on it opens the event's normal window, which does not pause either and waits until it is answered. A notice not clicked for `event_minor_seconds` (default 30, counted while game time runs) takes one of the event's options at random, all equally likely (`ai_chance` is not used), and goes away; a right click on it does so at once. At most two are shown, one above the other; more lie on top of them, the newest in front, and each keeps its own time. Works with country, province, `major` and `election` events; the AI is not affected. The look is in `interface/se_minor_event.gui`, `.gfx` and `gfx/interface/se_minor_event.dds` of the plugin. Without the plugin the game logs the line as an unexpected key and the event is a normal one. |
| `change_flag` | A new effect: `change_flag = "USA/USA_51"` gives the scope's country the flag `gfx/flags/extra/USA/USA_51.tga` (or `.dds`), found as the game finds a picture: in the mod first, then in the game. The flag is not tied to a government: it stays when the government changes, until `change_flag = default` gives back the government's flag. Folder and file names use letters, digits and `_` only, with no `__`. Any size works: the image is stretched over the flag like any other. It is kept in the save as the country flag `se_flag_USA__USA_51` (`/` written as `__`), so `has_country_flag = se_flag_USA__USA_51` tests it. A missing file is logged once, and the country keeps its normal flag. The tooltip reads `SE_CHANGE_FLAG_EFFECT` or `SE_CHANGE_FLAG_DEFAULT_EFFECT`; its `$FLAG$` is the text of the localisation key `USA__USA_51` (the path with `/` as `__`) when a CSV has it, else the path. Display only: every machine runs the effect the same way. Without the plugin the game logs the effect as unknown. |
| `change_country_name` | A new effect: `change_country_name = USA_empire` names the scope's country with the text of the localisation key `USA_empire`, and its adjective with `USA_empire_ADJ`. The name is not tied to a government: it stays when the government changes, until `change_country_name = default` gives back the government's name. The value is a localisation key (letters, digits and `_`), not the name itself. Without a text for the key, the key is shown; without one for `_ADJ`, the government's adjective is kept. Both are logged once. Only the English column is read. It is kept in the save as the country flag `se_name_USA_empire`, so `has_country_flag = se_name_USA_empire` tests it. The tooltip reads `SE_CHANGE_COUNTRY_NAME_EFFECT` (with `$NAME$`) or `SE_CHANGE_COUNTRY_NAME_DEFAULT_EFFECT`. Display only: every machine runs the effect the same way. Without the plugin the game logs the effect as unknown. |
| `has_empty_non_sea_adjacent_province` | A new trigger for a province scope: `has_empty_non_sea_adjacent_province = yes` is true when a neighbour of the province is land without an owner. The game's `has_empty_adjacent_province` also counts sea provinces, so it is always true on the coast, and ignores its `yes` / `no`; here `= no` is the opposite. It takes the same neighbours as the effect `random_empty_neighbor_province`, straits and impassable borders included, so that effect without a `limit` finds a province whenever it is true. False in a scope with no province. The game's trigger is unchanged. Without the plugin the keyword is unknown and the condition is dropped, so every machine of a multiplayer game needs it. Tooltip: `SE_HAVE_EMPTY_NON_SEA_ADJACENT_PROVINCE` / `SE_HAVE_NO_EMPTY_NON_SEA_ADJACENT_PROVINCE` |
| `total_and_vassal_num_of_ports` | A new trigger for a country scope: `total_and_vassal_num_of_ports = 5` is true when the country's `total_num_of_ports` plus the `total_num_of_ports` of each of its vassals, puppets and substates is at least 5. Every port they own counts, overseas and colonial ones included. Subjects of a subject and sphere members do not count. The game's triggers are unchanged. Without the plugin the keyword is unknown and the condition is dropped, so every machine of a multiplayer game needs it. Tooltip: `SE_TOTAL_AND_VASSAL_NUM_OF_PORTS_AT_LEAST` / `SE_TOTAL_AND_VASSAL_NUM_OF_PORTS_LESS_THAN` (`$VALUE$`). |
| `province_flags` | `has_province_flag = name` works in a province scope: true when `set_province_flag = name` was run on that province and not cleared since (false in a scope with no province). The engine has the keyword and the localisation (`HAVE_PROVINCE_FLAG`) but no trigger: it logged an unknown trigger and dropped it, so the condition was always true, even inside `NOT`. `set_province_flag` and `clr_province_flag` already worked and are saved with the province. Changes results of scripts that use it; reads game state only, the same on every machine. |
| `treaty` | Peacetime treaties, when a ticked mod asks for them (the Treaty System submod; `script_extender = "treaty"` in a `.mod`; or a mod with `common/se_partitions.txt` or `common/ai_interests.txt`). A "Propose Treaty" button in the diplomacy view (an 18th action, right of "Command Units"; "Justify war" is untouched) opens an editor where the player demands and offers terms (CBs with `is_treaty_cb = yes`: the plugin's `common/se_treaty_cbs.txt` adds 11, such as ceding a state or province, tributes, joining a sphere, becoming a puppet, releasing a puppet, freeing peoples; a mod may mark its own) and money. The other country answers in the vanilla box; the AI weighs what it gains against what it gives, relations and power (`treaty_ai_*` keys; `yesmen` makes it accept). `treaty_infamy = 1`: a term costs its CB's infamy. The script effects `dismantle = TAG`, `dismantled_by = TAG` and their `_gw` forms (Great War) make the winner impose a forced treaty on the loser after the peace, with a budget of points by the loser's rank (`treaty_dismantle_*` keys); a human dismantler picks the terms in a forced editor, an AI dismantler picks them itself; one forced treaty per loser per peace, however many goals carry the effect. `po_partition = yes` in a treaty CB lets the land become countries listed in the mod's `common/se_partitions.txt`. Every player in a multiplayer game needs the plugin. |
| `direct_immigration` | Needs the Direct Immigration submod, or a mod with its files. A "Direct Immigration" button left of the national focus in the province view. It opens a window like the national focus one, with four groups of options: attract immigrants by culture, encourage emigration by culture, attract by profession, encourage emigration by profession. The culture groups offer accepted, unaccepted and one option per culture living in the player's country, with arrows and a search box (by name, ignoring case and accents) when they do not fit. The profession groups offer one option per pop type the game loaded, whatever the mod: its localised name, and its icon from the mod's own `GFX_pops_mini` strip. Several options can be chosen per province, up to two per national focus the country has; the focuses are not used up. A chosen option has a gold frame, a click removes it, and "Remove Direction" clears the province; with Ctrl held it clears the whole country. The button in the province view is yellow while the province has a choice in force. Arrows on the map show the largest transfers of the last month that the choices caused, always, at the zoom levels that show unit arrows (type `seMigrantArrow` of the mod's `interface/*.gfx`, else the game's `moveArrow`). Migrants of an attracted group settle only in the provinces that attract it (pop types with `state_capital_only`: in the capital of that province's state); a group told to emigrate leaves its province much faster, while the same group in other provinces and everybody else in that province stay. Each choice in force adds `direct_immigration_admin` percent to the country's administration spending (default 20; 0 = free), paid from the treasury every day at the administration slider's setting and shown in the budget; bureaucrats do not earn more from it. The choices work in proportion to the administration spending actually paid: full effect with the slider at 100%, none at 0%; attraction holds up better in between (87% of its effect at 50%, 57% at 25%). The choices are kept in saves as country flags (`se_di_*`). **Changes results**: in multiplayer every player needs the same settings. The AI does not use it. It needs a mod whose `province_interface.gui` has the `direct_immigration` button and the `direct_immigration_window` window; without them nothing changes. `direct_immigration_log = 1` logs each opening and click. |
| `vassal_map_color` | On the political map a substate or puppet is drawn in a blend of its overlord's colour and its own: `vassal_map_color_own` percent of its own (default 30; 0 = the overlord's colour, 100 = vanilla). Each vassal stays distinct while reading as a shade of its overlord; occupation stripes use the same shades. Uses the current colour of both countries, per-government colours included. Display only: the country's colour and saves are untouched. |
| `claimed_land` | Off by default. A colonial level below the protectorate: `colonial = 3` in a province's history file, for all the provinces its owner has in the region. Nothing in game creates it: colonising still makes a protectorate. It behaves as a colonial state (no factories, `is_colonial` is true), needs the pop size of a protectorate for regiments and costs no colonial points to keep. Its owner can make it a protectorate with the button of the province view, for `COLONIZATION_CREATE_PROTECTORATE_COST`; the AI never does. Where it joins a protectorate or a colony of the same owner in the region, all of it takes that level. The button gets an icon of its own on claimed land. Multiplayer: every player needs the same value. How to use it in a mod: [Claimed land](#claimed-land). |
| `colonial_map_color` | On the political map colonial provinces are paler than states: `colonial_map_color_colony`, `_protectorate` and `_claimed` percent of the owner's colour, the rest white. The stripes of an occupation keep the occupier's full colour. Display only. Off by default. |

## Claimed land

For a mod that wants land a country claims but does not control yet.

1. Set `claimed_land = 1` in `mod/script_extender/script_extender.ini` (and `colonial_map_color = 1` for the map colours).
2. In `history/provinces`, write `colonial = 3` in every province the country owns in the region:

   ```
   owner = ENG
   controller = ENG
   colonial = 3
   ```
3. Start a new game: a save keeps the levels it was made with.

| `colonial` | level | share of the owner's colour on the map |
|---|---|---|
| 3 | claimed land | 25% |
| 1 | protectorate | 50% |
| 2 | colony | 75% |
| 0, or no key | state | 100% |

The numbers are not in order because the game's own 1 and 2 keep their meaning. With `claimed_land = 0` the game still
accepts a 3, but shows it as a protectorate that can never be upgraded, so a mod that uses the level should ship the
option on. The icon is `gfx/interface/se_colony_icon.dds`, three frames of 28 x 28: claimed land, protectorate, colony.

The three texts are `SE_CLAIMED_LAND`, `SE_UPGRADE_TO_PROTECTORATE` and `SE_CANT_UPGRADE_TO_PROTECTORATE`; a mod can
define them in its own localisation.

## Tuning keys

The keys of `mod/script_extender/script_extender.ini` that set a number rather than turn a feature on. The AI treaty score
is `gain - give + relation + power - reluctance`, in war-score points (the peace cost of each term);
the AI accepts when it is at least 0. Details: `docs/re/systems/treaties.md` ("AI evaluation", "The
`dismantle` / `dismantle_gw` effects").

| ini key | default | meaning |
|---|---|---|
| `event_minor_seconds` | 30 | seconds of running game before a minor event answers itself (1-3600) |
| `vassal_map_color_own` | 30 | percent of a vassal's own colour in its map colour (0 = the overlord's, 100 = vanilla) |
| `colonial_map_color_colony` | 75 | percent of the owner's colour in a colony, 0 to 100 (100 = vanilla) |
| `colonial_map_color_protectorate` | 50 | ... in a protectorate |
| `colonial_map_color_claimed` | 25 | ... on claimed land |
| `direct_immigration_admin` | 20 | percent each choice in force adds to the country's administration spending, 0 to 1000 (0 = no cost) |
| `treaty_infamy` | 1 | a term costs its CB's infamy, as a war goal |
| `treaty_ai_reluctance` | 10 | points the AI wants on top of a fair deal |
| `treaty_ai_give_weight` | 150 | percent: what the AI gives counts this much against it (above 100: fair deals get refused) |
| `treaty_ai_money_per_point` | 100000 | pounds the AI counts as one war-score point |
| `treaty_ai_relation` | 8 | points at the best relation, minus that at the worst |
| `treaty_ai_core_gain` | 2000 | percent: worth of a province with its core when the AI gets one |
| `treaty_ai_core_give` | 4000 | percent: worth of a province with its core when the AI gives one |
| `treaty_ai_power` | 5 | points per 100% the proposer is stronger than the AI |
| `treaty_ai_power_cap` | 300 | percent of advantage counted at most |
| `treaty_ai_neighbour` | 200 | percent of the power term when the two border each other |
| `treaty_ai_coerce_ratio` | 300 | from this percent of the AI's strength, a bad relation helps the proposer, not the AI |
| `treaty_ai_hostile` | 100 | percent of the relation points it then gives |
| `treaty_ai_third_party` | 0 | percent of value of a gained term for a third country (liberate, release) the AI has no stake in (stake = borders the AI, in its sphere or its puppet, or holds the AI's cores) |
| `treaty_dismantle_leader` | 300 | points of a forced treaty when the dismantled country led a side of the war |
| `treaty_dismantle_gp` | 250 | points when it is a great power |
| `treaty_dismantle_secondary` | 150 | points when it is a secondary power |
| `treaty_dismantle_other` | 100 | points for any other country |
| `treaty_dismantle_gw` | 200 | percent: the points of `dismantle_gw` / `dismantled_by_gw` |
| `treaty_dismantle_infamy_min` | 10 | hundredths of infamy for the first point past the budget |
| `treaty_dismantle_infamy_max` | 100 | hundredths of infamy the cost per point rises towards |
| `treaty_dismantle_infamy_half` | 50 | points past the budget at which the cost is half of the way from min to max |
| `treaty_dismantle_ai_overspend` | 0 | points an AI dismantler goes past the budget at most |
| `treaty_dismantle_ai_max_states` | 35 | percent of the loser's non-colonial states an AI dismantler takes at most |
| `treaty_dismantle_ai_max_new` | 3 | countries an AI dismantler creates at most in one treaty |
| `treaty_dismantle_ai_border` | 150 | percent of a land term's value to an AI dismantler when it borders the gainer or land the treaty already gives it |
| `treaty_dismantle_ai_adjacent` | 120 | percent for the first state of a country yet to exist when it borders land the treaty gives to someone else (later states must border its own) |
| `treaty_dismantle_ai_exclave` | 0 | percent when it borders neither; 0 = never taken until a neighbour is (colonies and a new country's first state keep 100) |
| `treaty_dismantle_ai_ally` | 130 | percent of the value of a term whose third country is an ally of the AI (allied cores, colonies to an ally; colonies go to great or secondary powers only) |
| `treaty_dismantle_ai_coastal_only` | `europe` | continents (names of `map/continent.txt`) where an AI dismantler takes colonial states only on the coast or next to one it takes in the same treaty; empty = anywhere |
| `treaty_dismantle_ai_home_continent` | 150 | percent of the value of a colony on the continent of the AI dismantler's capital |
| `treaty_dismantle_ai_near_continents` | `asia` | continents where an AI dismantler prefers land near its own provinces |
| `treaty_dismantle_ai_near` | 50 | percent added to a land term's value there at distance 0, falling to `far` at `near_range` |
| `treaty_dismantle_ai_near_range` | 1500 | map pixels (`unit` positions of `map/positions.txt`) from which a land term there is worth `far` |
| `treaty_dismantle_ai_far` | 50 | percent of a land term's value there from `near_range` on |
| `treaty_dismantle_ai_colony_repeat` | 70 | percent: each colony the treaty already takes on a `near` or `coastal_only` continent scales the next one's value |
| `treaty_dismantle_ai_infamy` | 40 | percent of the value of a term that costs the AI dismantler infamy (land without a claim); 0 = never; it stays under `BADBOY_LIMIT` |
| `treaty_dismantle_ai_interest` | 200 | percent of the value of land listed for its gainer in the mod's `common/ai_interests.txt` (`TAG = { REGION ... provinces = { id ... } }`, as the partitions file): taken, or given to an ally, after cores and before colonies; a single province (cede province, for the AI or an ally) is taken only next to the gainer's land or land it gets in the treaty, interest land excepted |
| `treaty_dismantle_ai_frontier` | 150 | percent of the value of land freed to a third country (liberate, free peoples, partition) when it borders another country or the sea |
| `treaty_dismantle_ai_abroad` | 50 | percent of the value of the loser's homeland on a continent other than the gainer's: only next to land the gainer already owned, never chained through land it gets in the treaty (interest and colonies apart); 0 = never |
| `treaty_dismantle_log` | 0 | diagnostics: log every term an AI dismantler picks, with its value and the land rule that set it |
| `buildings_ai_log` | 0 | diagnostics: log the AI's constructions and a summary every 30 days |
| `direct_immigration_log` | 0 | diagnostics: log each opening of the window, option clicked and order carried out |
| `treaty_log` | 0 | diagnostics: log what the treaty editor lists and refuses, at every click |

How it works, with the addresses: `docs/re/systems/map-modes.md` (map modes, political colours), `docs/re/systems/buildings.md` (province buildings, `country_upgrade`, `buildings_ai`), `docs/re/systems/casus-belli.md` (`po_demand_province`), `docs/re/systems/treaties.md` (`treaty`, the dismantle effects, partitions) and `docs/re/systems/effects.md` (how a plugin adds a script effect).

## Building

Built with the rest of the repository (`build.cmd`); turn it off with `-DBUILD_SCRIPT_EXTENDER=OFF`.
