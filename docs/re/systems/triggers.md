# Triggers, scopes and effects

The script condition/effect machinery shared by events, decisions, CBs and everything else.

Sources: this repo's sessions (2026-10-01..04). Raw material: [raw/trigger-classes.txt](../raw/trigger-classes.txt),
[raw/trigger-vtables.txt](../raw/trigger-vtables.txt), [raw/rtti-vftables.txt](../raw/rtti-vftables.txt).

## Summary

- Every trigger class has an RTTI name (`CTagTrigger`, `CIsAiTrigger`, ...); 236 exist. `Evaluate` is
  vtable slot 6 (`+0x18`): `bool __thiscall Evaluate(scope)`.
- Every top-level block (`potential`, `allow`, `can_use`, event `trigger`, MTTH modifiers) is an
  embedded `CAndTrigger`: `{vftable, 0x18D, vector<CTrigger*> begin/end/cap}`, 0x1C bytes.
- Containers short-circuit in file order. Nothing is cached or reordered, so a block costs exactly
  "children evaluated until the first decisive one". Typical cost: tens of ns per block.
- Lesson from three features: a hook on a call that costs tens of ns cannot win, because the hook
  costs as much as the work. Remove the work from the loop instead.

## Containers **[C]**

| class | vtable | `Evaluate` | semantics | empty block |
|---|---|---|---|---|
| `CAndTrigger` | `0x00DF9994` | `0x008B8260` | false at the first false child | true |
| `COrTrigger` | `0x00E2FB70` | `0x008B88A0` | true at the first true child | false |
| `CNotTrigger` | `0x00E2FBA8` | `0x008B9240` | `NOT (a OR b ...)`: false at the first true child | true |

`CContextTrigger` (`0x00E2FBE0`) is a scope change (`FROM = { }`, `owner`, ...).

- **Every trigger has the children vector.** `CTrigger` holds it at `+0x08`, and slot 4 adds to it. 17 classes evaluate it:
  the three above, `CMTTHModifier`, `CContextTrigger`, `CRegionScopeTrigger`, nine `CAny*` classes, `CAllCoreTrigger` and
  `CWarCountriesTrigger`. All but `OR` and `NOT` ask each scope they try for every child, and stop at the first false. **[C]**
- **Not every block goes through `Evaluate`.** The pop code runs the children of a modifier in a loop of its own
  (`Pop_DailyChances`, `CAdditiveMTTH_Evaluate`, the settling loop in `Country_DailyUpdate`). A hook on `CAndTrigger_Evaluate`
  misses them; `condition_profiler` puts a block of its own into the vector instead. **[C]**
- **The parser when slot 4 is called** still holds the key and the value of the condition; its file name and line are
  in the object at `[ScriptParser+0x1C]+0x04`. **[C]**

## Scope (`CEventScope`, ctor `0x008A8650`) **[C]**

| offset | |
|---|---|
| `+0x08` / `+0x0C` | country reference (tag, index) |
| `+0x10` | province index (province scope) |
| `+0x24` | THIS scope (initialised to self) |
| `+0x30` / `+0x34` | FROM reference |

The ctor writes up to `+0x48`; the event code copies 0x48 bytes (`EventScope_Copy` `0x008A88D0`).

The patch keeps these offsets, the container vtables and the `Evaluate` slot in one header,
`patch/src/game/triggers.h`, which `cull_cb_checks`, `cull_decision_checks`/`parallel_decisions` and
`parallel_events` share.

## Values

- Country references (`tag = X`, `war_with = THIS`, ...) use the parser `0x008D3F50`: literal tag,
  `THIS` (token `0x405`) or `FROM` (`0x3DE`). The flags land at `+0x18` (THIS) and `+0x19` (FROM);
  the literal's country index at `+0x20` (tag chars at `+0x1C`).
- The generic int/float/bool parsers also accept `THIS`/`FROM` and set the same flags, even when the
  class's `Evaluate` ignores them.
- Bool values: `yes` = token `0x29F` (parser `0x008B93B0`). `CIsAiTrigger` (`0x00E30EE8`) keeps it at
  `+0x1C` and tests `world+0xAEC[country] == 0`.

## Classification of the 236 classes

By decompiling every `Evaluate` and looking for `scope+0x24`, `scope+0x30/+0x34`, child evaluation or
scope construction: 174 scalar (read only the scope country, literals and globals), 20
country-reference, 40 pair-dependent, 2 helpers reviewed as scalar. Table:
[raw/trigger-classes.txt](../raw/trigger-classes.txt); generated header used by `cull_cb_checks`:
`patch/src/features/performance/cb_cull_triggers.h`.

## `has_empty_adjacent_province` counts the sea (2026-12-25)

Names in `symbols/` (`CHasEmptyAdjacentProvinceTrigger_*`, `CHasEmptyAdjacentStateTrigger_*`,
`RandomEmptyNeighbor_Collect`, struct row `CProvince+0x5C`).

- **What it tests.** `0x008D6A30` walks the neighbour entries of the scope's province and returns true at the
  first one with owner index 0 (`+0x12C`). Nothing asks whether the neighbour is land. **[C]**
- **The sea is in that list, and has no owner.** Every sea province is an ordinary province, created with owner 0,
  and the entries include land-to-sea pairs. The game's own `cache/adjacencies.bin` (3.04, unmodded) has 1715 of
  them: 1196 of the 2703 land provinces touch the sea. **[C]** That no sea province is ever given an owner is **[I]**.
- **Result:** the trigger is always true in a coastal province, even with every land neighbour owned. It is right
  only in a landlocked one. Lakes count too when the map lists them as sea provinces.
- **The effect does it right.** `random_empty_neighbor_province` (`0x0088D1A0`) takes a neighbour only when it is
  land (geography `+0x2A`) **and** has owner 0. So the trigger can pass where the effect finds nothing to do. **[C]**
- **The value is not read:** `has_empty_adjacent_province = no` means the same as `= yes`. Use
  `NOT = { has_empty_adjacent_province = yes }`. **[C]**
- **The kind of border is not read either** ([province-adjacency.md](province-adjacency.md)): straits, canals and impassable borders count. **[C]**
- **`has_empty_adjacent_state`** (`0x008D6D90`) has the same flaw over all the provinces of the state, and is
  true at once when the scope's province has no state (`CNullState`), as in an unowned one. **[C]**
- **In scripts:** `any_neighbor_province = { empty = yes }` is no way round, because that trigger skips provinces
  without an owner (`0x008C6150`): it is always false. Name the provinces instead (`<id> = { empty = yes }`). **[C]**
- **Replacement:** the Script Extender's `has_empty_non_sea_adjacent_province` asks what the effect asks and reads
  its yes/no. The vanilla triggers are unchanged, so existing scripts keep their results.

## Counting ports (2026-12-26)

- **`num_of_ports`** (`0x008BFB50`) is `country+0xDD0 >= x`: the owned provinces with a port in the capital's area
  (`CProvince+0xE8`), which the game's text calls home ports. An area is the provinces under one controller joined
  through the neighbour entries (`OwnerArea_Fill` `0x0048DAA0`). **[C]**
- **`total_num_of_ports`** (`0x008C00C0`) is `country+0xDD4 >= x`: every owned province with a port. **[C]**
- Neither counts subjects. `Country_Recalculate` (`0x00515490`) refreshes both, and the list of living vassals and
  substates at `+0xD38`. **[C]**
- **With subjects:** the Script Extender's `total_and_vassal_num_of_ports` adds up the `+0xDD4` of the
  country and of every country in that list.

## Recipe: a new trigger

As for an effect ([effects.md](effects.md), "Recipe: a new effect"), with these differences:

1. **Factory:** `TriggerBlock_AddChild` (`0x008B33E0`). `game/triggers.cpp` hooks it once
   (`game::add_trigger_builder`, `build_trigger_template`, `copy_trigger_vtable`); two hooks of their own would
   refuse each other. The new child is the last pointer of the vector at the block's `+0x08/+0x0C`.
2. **Template:** a class whose parse (slot 9) fits. `has_empty_adjacent_province` (0x6DF, 0x20 bytes) takes a bool
   and keeps it at `+0x1C`; `total_num_of_ports` (0x782, 0x20 bytes) an int, also at `+0x1C`; `has_country_flag` (0x40A) keeps
   a name.
3. **Evaluate** (slot 6): `bool thiscall (scope)`, RET 4. It can run on worker threads: read only.
4. **Tooltip** (slot 10): thiscall `(std::string* out, scope, bool negated, int depth)`, RET 0x10. `out` is
   uninitialised; the text ends in a newline, and the parent adds the indent and the yes/no mark. **[C]**

### Tooltip of `civilization_progress` **[C]**

`CCivilizationProgressTrigger_Describe` (`0x008D39A0`) is a copy of the one of the casus belli progress condition
(`0x008D3750`). Both write trigger `+0x1C` (x1000) with `Fixed_ToString` and no decimals, but a CB's progress runs to 100
and this one to 1, so `$PERCENTAGE$` is 0. The key is `TRIGGER_CIV_PROGRESS_LESS` for the plain condition and
`TRIGGER_CIV_PROGRESS_ATLEAST` in a `NOT` (slot 10's `negated`), the opposite of what the names say; the game's
localisation has neither. Fixed by `fix_civilization_progress_text` (`cp_civ_progress_*` in `patch_sites.csv`).

## Effects

`CEffect` blocks execute through slot `0x2C` (block) / slot 11 (`+0x2C`) per effect:
`__thiscall Execute(scope, arg2)`, **two** stack arguments, `RET 0x8`. Ghidra's parameter count follows
usage, not the convention: check the `RET imm16` before hooking a virtual (a one-argument hook here
crashed on load).

| effect | vtable | `Execute` |
|---|---|---|
| `CSetCountryFlagEffect` | `0x00E2AC88` | `0x008829E0` |
| `CClrCountryFlagEffect` | `0x00E2ACC0` | `0x00882A40` (flag name std::string at `+0x20`, country = `scope+0x0C`) |
| `CSetGlobalFlagEffect` | `0x00E2AD68` | `0x00882B60` |
| `CClrGlobalFlagEffect` | `0x00E2ADA0` | `0x00882BA0` |
| `CSetProvinceFlagEffect` | `0x00E2ACF8` | `0x00882A90` |
| `CClrProvinceFlagEffect` | `0x00E2AD30` | `0x00882B00` |

## Flags (2026-10-31)

Names and addresses in `symbols/` (`CFlags_*`, `CHasCountryFlagTrigger_*`, struct rows `CFlags`,
`CFlagEntry`, `CProvince+0x328`, `CCountry+0x1B0`).

- **Storage.** A `CFlags` is a tree of 0x20-byte entries `{std::string name, u8 set}`: the global flags
  at `world+0x64`, a country's at `+0x1B0`, a province's at `+0x328`. Lookup is the object's slot 2
  with the name. `set_*_flag` sets the entry (or adds one), `clr_*_flag` writes 0 and keeps the entry.
  **[C]**
- **Save.** The country and the province write `flags = { name = yes ... }` (token 0x40D), set entries
  only, and read it back on load; a province writes the block only when its count is not 0. **[C]**
- **One write per flag.** All three go through `CFlags_WriteSet`, which writes each set entry with one call
  (`0x0043C4C4` -> `FlagWriter_WriteYes`). **[C]** that it is its only caller, **[I]** for the global flags: the
  world reads its `flags` through the same interface (`world+0x88`), but its writer was not read. The Script Extender skips its own flag `script_extender_loaded` there (site `se_loaded_flag_write`).
- **Province effects.** `set_province_flag` / `clr_province_flag` act on the scope's province
  (`CEventScope+0x10`) and set `g_mapView+0x3A28`, the map's dirty flag: the map draws a sprite for
  some province flags. **[C]** effects, **[I]** purpose.
- **`has_province_flag` is missing.** The keyword exists (token 0x43B), but there is no trigger class
  and `TriggerBlock_AddChild` has no case for it. Its default case tries a tag, region or unit scope,
  then logs an unknown trigger and appends nothing. So `has_province_flag = x` is always true, and so is
  `NOT = { has_province_flag = x }`, because an empty `NOT` is true. The vanilla localisation has the
  keys `HAVE_PROVINCE_FLAG` / `HAVE_NOT_PROVINCE_FLAG`, which the exe never references. **[C]**
- **Fix** (Script Extender `province_flags`, sites `se_trigger_factory`, `se_province_flags_*`): a hook on the factory entry
  builds a `has_country_flag` trigger for 0x43B and gives it a copied vtable:
  - Evaluate looks the name up in the province of the scope, and is false without one, like
    `CTerrainTrigger`;
  - the tooltip is the `has_country_flag` one, but its two key assignments take the province keys
    while it runs for this trigger.

  **[C]**

## Keywords

All script keywords get a token id in `Tokens_RegisterKeywords` (`0x00C381C0`), pattern
`MOV EDX,<string>; ...; MOV ECX,<id>`. To find a keyword: `grep -boa` the string in the exe, convert
the `.rdata` offset to a VA (+0x401A00), `xref` it. Per-class keyword maps:
[raw/cb-keyword-map.txt](../raw/cb-keyword-map.txt), [raw/decision-keyword-map.txt](../raw/decision-keyword-map.txt).

## Region and owner scopes in conditions

`REGION = { ... }` is a `CRegionScopeTrigger` (`CRegionScopeTrigger_Evaluate` `0x008C5DA0`, vtable slot `0x00E30608`). It copies the scope,
clears its country, sets the province index (+0x10) to each province of the region in list order and returns true at
the first one for which all children pass. The region is at trigger+0x1C: first node +0x08, count +0x10; node
{province index, ?, next +0x08}. **[C]**

`owner = { ... }` is a `CContextTrigger` (`CContextTrigger_Evaluate` `0x008B94B0`) with a target object at +0x1C whose first field is the
token, 0x295 for `owner`. `EventScope_ResolveTarget` (`0x00876240`) copies the scope, sets the country to the province's owner and
the province to 0, so the children cannot tell two provinces of one owner apart. `fast_region_scopes` rests on
that. **[C]**
