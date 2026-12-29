# The Grand Loader & Victoria II Performance and Stability Patch

Runtime patches for Victoria II 3.04.

- **The Grand Loader**: a plugin loader (`dinput8.dll`).
- **Victoria II Performance Patch**: a plugin that makes the game faster without changing its results.
- **Script Extender**: a plugin with new script keywords and map modes.
- **Other Mods**: Direct Immigration and the Treaty System, two mods that use the Script Extender.

Don't forget to join our [discord server](https://discord.gg/xuDjNrmpFR).

## Features

What the Script Extender adds. Details, settings and texts of each: [script_extender/README.md](script_extender/README.md).
For the Performance Patch, see [docs/README.md](docs/README.md).

### Triggers

| trigger | type | scope | true when |
|---|---|---|---|
| `has_province_flag = name` | Broken in base game | province | the province has the flag; the base game ignores the condition |
| `has_empty_non_sea_adjacent_province = yes` | New | province | a neighbour is land without an owner; the game's `has_empty_adjacent_province` also counts sea |
| `total_and_vassal_num_of_ports = 5` | New | country | the country and its vassals, puppets and substates have at least 5 ports |
| `has_global_flag = script_extender_loaded` | New | any | the Script Extender is running, so a mod can [warn players who lack it](script_extender/README.md#warning-players-who-do-not-have-it) |

### Effects

| effect | type | what it does |
|---|---|---|
| `change_flag = "USA/USA_51"` | New | gives the country the flag `gfx/flags/extra/USA/USA_51.tga`, whatever its government; `default` undoes it |
| `change_country_name = USA_empire` | New | names the country with the localisation keys `USA_empire` and `USA_empire_ADJ`; `default` undoes it |
| `dismantle = TAG`, `dismantled_by = TAG` | New | the winner imposes a forced treaty on the loser after the peace; `dismantle_gw` and `dismantled_by_gw` are the Great War forms. Needs the Treaty System |

### Modifiers

For country and province modifiers: technologies, inventions, reforms, national values, events and so on.

| modifier | type | what it does |
|---|---|---|
| `rich_income_modifier` | Broken in base game | scales what rich pops earn |
| `middle_income_modifier` | Broken in base game | scales what middle pops earn |
| `poor_income_modifier` | Broken in base game | scales what poor pops earn |

The base game reads them only from province modifiers, and applies them to the money artisans spend on inputs.

### Other script and mod files

| where | what | type | what it does |
|---|---|---|---|
| `common/cb_types.txt` | `po_demand_province = yes` | New | a war goal for one province instead of a state |
| `common/cb_types.txt` | `is_treaty_cb = yes`, `po_partition = yes` | New | the CB can be a treaty term; its land can become new countries. Needs the Treaty System |
| an event | `background = "war"` | New | gives the event's window its own background image |
| `common/buildings_ai.txt` | one block per building | New | the AI builds the mod's own province buildings |
| `history/provinces` | `colonial = 3` | New | [claimed land](script_extender/README.md#claimed-land), a colonial level below the protectorate. Off by default |

### In game

- **Building map mode:** click the infrastructure map mode again to go through every province building.
- **Upgrade everywhere:** Ctrl+Shift+click on a building's Expand button expands it across the whole country.
- **Vassal colours:** substates and puppets are drawn as a shade of their overlord.
- **Colonial colours:** colonial provinces are paler than states, by level. Off by default.
- **Direct Immigration** (Other Mods): choose, per province, which cultures and professions to attract or send away.
- **Treaty System** (Other Mods): propose treaties in peacetime, trading land, subjects and money.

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

## Contributing

Building, code layout, rules and releases: [docs/Contributing.md](docs/Contributing.md).

## License

[MIT](LICENSE): use, change and redistribute it, in your own mod too, as long as you keep the copyright notice and
the license text with it. It covers this project's own work, not Victoria II: the game, and anything here taken from
it (such as the decompiled excerpts in `docs/re/raw/`), belongs to its owners.
