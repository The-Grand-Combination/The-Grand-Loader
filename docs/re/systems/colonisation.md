# Colonisation: colonial range and colonial levels

How the game decides that a country reaches a province with its colonies. Found for the Script
Extender's AI dismantler (2026-11-01), which lets the AI take a colonial state only within the game's
colonial range. Names and addresses in `symbols/` (`Country_HasColonialRangeTo`, `Country_CanColonizeProvince`,
`Province_Distance`, `ProvinceSource_PairDistance`, `g_navalBaseIndex`, struct rows `CCountry+0xA38`,
`CCountry+0x10C`, `CProvince+0x58`, `+0xDC`, `+0xE0`, `+0x15C`, `+0x164`, `ProvinceSource+0x2AA4..+0x2AB8`).

## Summary

- There is no stored "colonial range" per country. It is computed on demand from the naval bases:
  a province is in range when one of the country's naval bases is within
  `100 + effective level x colonial_range` of it, `colonial_range` being the naval base building's
  field of `buildings.txt` (`CBuilding+0xDC`, x1000), the level `CProvinceBuilding+0x24` (x1000). **[C]**
- Distances come from a precomputed table of the province source, in map units x1000. **[I]**
- The colonial map mode (`MapColor_Colonial`) and `Country_CanColonizeProvince` use the same check, the
  latter only for coastal targets and after the adjacency and colonisation-state tests. **[C]**

## `Country_HasColonialRangeTo` (`0x004BC020`) **[C]**

`EAX = CountryRef* {tag, index}`, stack `(CProvince* target)`, `RET 4`, returns AL. Callers:
`Country_CanColonizeProvince` (`0x004BBF42`) and `MapColor_Colonial` (`0x00801F25`).

For each node of the country's province list at `country+0xA38` (nodes `{province, ?, next}`):

1. skip a blockaded province (`+0x170`) and one the country does not control (`+0x134 != +0x12C`);
2. `Province_Distance(country+0x10C, &d, province+0x58)` with `EAX = target+0x58` (`+0x58` is the
   province id): `d` in map units x1000; skip when `d <= 0`;
3. the naval base: `[[province+0x118] + g_navalBaseIndex*4]` (`CProvinceBuilding*`); its type's
   `colonial_range` (`CBuilding+0xDC`, x1000); when `<= 0` the range is 0;
   else `range = effectiveLevel(x1000) x colonial_range(x1000) / 1000 + 100000` (`__alldiv`), that is
   `100 + level x colonial_range` in map units x1000;
4. true when `d <= range`.

False when no province qualifies. Base range 100 even at level 0 of a province that has the building
entry, since every province has an entry per building (the vector is indexed by `CBuilding+0x134`).

## `Province_Distance` (`0x00456700`) **[I]**

`EAX = to id`, stack `(cache, int* out, from id)`, `RET 0xC`. First `ProvinceSource_PairDistance(from,
&out, to, &known)` (`EDI = g_provinceSource`, thiscall-like with the ids in ECX / stack); when the pair is
known and `cache` (the country's object at `+0x10C`, a map keyed by province id, `std::map` lookup
`0x0093D080`) holds an entry for `to` whose `+0x14` is not `to`, the entry's `+0x10` replaces the distance.
Else the table's value. The cache's meaning is open (a per-country distance override, canals?).

## `ProvinceSource_PairDistance` (`0x0049B7F0`) **[I]**

`EDI = g_provinceSource`; provinces at `+0x2AA4` (array of `CProvince*` by id). Each province has a
distance-node index at `+0xE0` (−1: none, then the node of the province at `+0xDC` is used). With both
nodes, the pair index into a triangular table: `(n − 1) x lo − lo(lo − 1)/2 + hi` with `n` at `+0x2AB0`;
the distance is `u16` at `+0x2AB4` x 1000, the "known" flag a byte at `+0x2AB8`. Without a node on either
side the result is a large constant (unreachable).

## `Country_CanColonizeProvince` (`0x004BBD60`) **[I]**

`EAX = CountryRef*`, stack `(CProvince*)`, `RET 4`. In order: the province is land (`geo+0x2A`); the
colonisation state (`province+0x15C` → `CColonizationData`, `+0x164`) allows it; the country's colonial
points (`country+0xBCC` → `+0x54 + +0x294` against `FUN_004CB480` x 1000) suffice; the province has no
owner; the country is a great or secondary power (`Country_GetRankClass` 1 or 0); the crisis and the
colonisation data's own tests; then true when the province borders the country's land (`FUN_004B7F50`
over the region's provinces, `FUN_004B7FD0`), else for a coastal province (`+0x158`) when
`Country_HasColonialRangeTo`.

## Use by the Script Extender

`game/map.cpp` `in_colonial_range` calls `Country_HasColonialRangeTo` with a `CountryRef` built from the
country's tag (`country+0x1C`) and index; the AI dismantler (`treaty_ai_dismantle.cpp`) asks it for every coastal province of
the states a term moves, once per candidate. An AI dismantler takes a colonial state only when that is true (land of
interest apart); a colony that borders its land passes the border rule before this one, as in the game.
Reads only: deterministic on every machine.

## Colonial levels: protectorate, colony, state

Investigated 2026-12-28 for the extra level below. **[C]** unless marked.

### Data

The level is one int, kept twice: `CProvince+0x190` (saved) and `CState+0x84` (rebuilt from the provinces).

| value | meaning | tooltip key |
|---|---|---|
| 0 | full state | |
| 1 | protectorate | `PW_PROTECTORATE` |
| 2 | colony | `PW_COLONY` |

The way up is 1 -> 2 -> 0. An owned province with no `colonial` key is level 0.

- Save and history key: `colonial` (token `0x760`). `Province_WriteFields` writes it when it is above 0;
  `Province_OnKeyword` reads `yes` as 1, `no` as 0 and any other value as an int, with no upper limit.
- `State_SetColonialLevel` (`0x004D2260`: `ECX` = state, `EDX` = level) writes the state and all its provinces.
- `State_AddProvince` (`0x004CEAE0`) levels a province with the state it joins: a province at 0 takes the state's level,
  otherwise the state takes the higher number of the two. When only the state rises, the provinces already in it are
  not rewritten there.
- `Country_RebuildStates`: a region where the owner already has a level 0 state ends at 0 (`0x00521BC8`).
- Land taken by a civilized country from an uncivilized one becomes level 2 (`TransferProvinces` `0x004B5D1D`,
  `Country_RebuildStates` `0x0052199D`).
- A released country's capital state goes to 0 (`0x004ECF14`), and so do its provinces (`0x004ECD48`, I).

### Changing level

| step | command | condition | cost in free colonial points |
|---|---|---|---|
| none -> 1 | `CCreateProtectorate` (`0x0058A150`) | region in phase 3, the country leads it | `CREATE_PROTECTORATE_COST` |
| 1 -> 2 | `CCreateColonyCommand` (execute `0x00585490`, check `0x00585870`) | level == 1 | `CREATE_COLONY_COST` x provinces (`State_ColonyCost` `0x004D5E90`) |
| 2 -> 0 | `CCreateStateCommand` (execute `0x00584F40`, check `0x00585210`) | `State_CanBecomeState` (`0x004D1E40`) | `State_StatehoodCost` (`0x004D5D10`) |

- `State_CanBecomeState`: level == 2, owner not at war (`+0x67C`), the state has pops (`+0xC8`), and its ratio of bureaucrats
  (`+0xB8`, I) is above `STATE_CREATION_ADMIN_LIMIT`.
- `State_StatehoodCost` = `CREATE_STATE_COST` x provinces x min(1, distance / `COLONY_STATE_DISTANCE`). It is 0 when the state's
  capital is in the same area (`CProvince+0xE8`) as the owner's capital (I).
- `State_MakeFull` (`0x004D1FA0`) sets level 0, clears the timed modifiers of the provinces, adds `COLONY_TO_STATE_PRESTIGE_GAIN`,
  merges the country's level 0 states of one region (`Country_MergeFullStates` `0x00520ED0`) and fires
  `on_colony_to_state` and `on_colony_to_state_free_slaves`. Level 1 -> 2 fires nothing.
- The console command `alwaysupgradecolony` (`g_alwaysUpgradeColony`) skips the conditions, not the costs.

### Maintenance

`Country_UpdateColonialPoints` (`0x00545BE0`) fills `CCountry+0x15C4` (total) and `+0x15C0` (used); free = total - used. Used:

- level 1: provinces x `PROTECTORATE_PROVINCE_MAINTAINANCE`;
- level 2: provinces x `COLONY_PROVINCE_MAINTAINANCE` + factories x `COLONY_INDUSTRY_MAINTAINANCE`
  + the sum of the provinces' infrastructure x `COLONY_RAILWAY_MAINTAINANCE`;
- plus the points invested in regions still being colonised.

The same sum is written out again in the top bar tooltip (`0x006DE873`, `0x006DECEF`) and in the AI
(`0x0084CB45`, `0x0084CCCF`), so a change to it has to be made in all of them.

The defines (prefix `COLONIZATION_`) are at `[g_economyDefines+0x40]`, x1000: `+0x110` protectorate province, `+0x114` colony province,
`+0x118` industry, `+0x11C` railway, `+0x138` state cost, `+0x13C` protectorate cost, `+0x140` colony cost, `+0x144` distance.

### Where 1 and 2 differ

Few places compare the number. Everything else asks only whether it is above 0.

| place | what |
|---|---|
| `0x004D1E8F` `State_CanBecomeState` | == 2 |
| `0x004D1ED0` `State_CanBecomeColony`, and the same test inline in `0x00585490`, `0x00585870`, `0x00748820`, `0x007192A0`, `0x007BF40E`, `0x0084D1D0` | == 1 |
| `0x00545BE0`, top bar, AI (above) | maintenance |
| `0x00965870` `Pop_MaxRegiments` | pop size per regiment: `PROTECTORATE`, `COLONY`, else `NONCORE` multiplier (military defines `+0x30`, `+0x34`, `+0x38`) |
| `0x0073F495` `CProvinceView_FrameUpdate` | frame of `colony_button`: 1 for level 1, else 2 |
| `0x00745BBA`, `0x00745EC4` `CProvinceView_OnTooltip`; `0x007BF1F5` population view | == 2 shows the colony text, anything else the protectorate one |
| `0x006DDDEE` top bar, `0x0084C6D0` AI | == 2 on provinces, when choosing land to release as a dominion (I) |

Tests of "above 0" (over 50 through `province->state` alone): no factories (`Factory_CanBuild`, `ProductionType_CanUse`), colonial instead of internal
migration, the `is_colonial` trigger, no assimilation at the normal rate, no part in the upper house and voting code
(`0x00527D10`, I), pop militancy and consciousness, the AI's national focus, forts and naval bases, war goal value.

### Claimed land (level 3)

Built 2026-12-28 as the Script Extender's `claimed_land`, off by default. A game with it on loads; its screens and the
upgrade are not confirmed yet. Level 3 is below the protectorate, although its
number is higher: the engine takes any number above 0 as colonial, and 1 and 2 keep their meaning in saves and mods.
It comes from history files only (`colonial = 3`). Sites: `se_claimed_*` in `patch_sites.csv`.

- `State_AddProvince` takes the higher number of province and state. Where level 3 meets 1 or 2, both now take the 1 or 2,
  and so do the provinces already in the state.
- `CCreateColonyCommand` takes a state from 3 to 1, for one `CREATE_PROTECTORATE_COST`. The command itself is the game's, so
  multiplayer needs nothing new, but every machine must run the feature.
- `Pop_MaxRegiments` uses the protectorate multiplier.
- Left alone: maintenance (no case for 3, so none), the country alert for upgrades, and the AI (`0x0084D1D0`, == 1), which
  never upgrades claimed land.
- `colony_button` gets a sprite with three frames the first time a view shows claimed land; `Button_SetSprite` (vt `+0xE0`)
  keeps the position and deletes the old sprite.

Without the feature the engine still accepts a 3 (I): the tooltip says protectorate, the button shows the colony frame,
neither upgrade is possible, regiments use the non-core multiplier, and level 3 wins over 1 and 2 in `State_AddProvince`.

Facts the hooks rely on **[C]**:

- `0x0073F652` keeps the state in `EDX` across `State_CanBecomeColony` and passes it to `State_ColonyCost` from there.
- The population view pushes the length of the tooltip key (15) before the key itself, so a replacement key needs 15 characters.
- The tooltip keys are immediates that the loader relocates: their bytes on disk and in memory differ.

`colonial_map_color` paints the levels: see [map-modes.md](map-modes.md), "Political colours".

### What a level 3 would do today (I, from the listing)

A state at 3 loads and saves, and counts as colonial everywhere. But it costs no maintenance, cannot be promoted, uses
the `NONCORE` regiment multiplier unless the province is a core, shows the colony icon and reads "Protectorate".
Numbering a new step between colony and state as 3 fits `State_AddProvince`, where the higher number wins.
No script trigger or effect tells the levels apart: `is_colonial` is a boolean.

A save with level 3 opened without the plugin keeps that state stuck at 3, free of maintenance.

## Open

- What the country's object at `+0x10C` caches (`Province_Distance`).
- Whether the distance table covers all provinces or only ports and their neighbours (`+0xE0` = −1 case).
- What `CState+0xB8` counts exactly (by the tooltip, bureaucrats of accepted cultures over the population).
