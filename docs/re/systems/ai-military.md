# AI armies

How the AI chooses what its armies do: which one goes overseas, and how many brigades a province gets. Read for
the report "with 1k units the AI never does naval invasions" (2026-12-31).

Sources: our reading of the listing (`cp`). Nothing here was measured in a running game.

## Summary

The army code turns brigades into men with a constant 3 (thousand), and never reads the `max_strength` of the
unit type. With `max_strength = 3` that is right. With smaller brigades one test can never pass, and it is the one
that sends armies to distant regions. `fix_ai_brigade_size` puts the real figure in every place.

## Objects

| object | what it is |
|---|---|
| `CAIKing` | one per AI country; `+0x38` country index, `+0x214` list of its `CAIArmy` |
| `CAIArmy` | a group of armies with a home province (`+0xDC`) and, at times, a distant target (`+0xE0`); `+0xAC` its armies, `+0xBC` the fleets lent to it |
| `CAIAdmiral` | the fleets of the country; lends them to a `CAIArmy` (`AIAdmiral_LendFleets`, `0x00825810`) |
| `CUnit` | army or fleet; `+0x38` its brigades or ships |
| `CSubUnit` | brigade or ship; `+0x38` its definition, `+0x3C` its men x1000 |
| `CSubUnitDefinition` | one per unit type; `+0xB0` `max_strength` x1000 |

While the jobs of an AI country run, each of its units also has a planned list, `+0x90` with its count at `+0x98` and
its men at `+0x8C`. `AI_FillPlannedUnits` (`0x005DCAC0`) fills it before the jobs and `0x005DCB70` empties it after.
Orders are commands that take effect later; the planned list already shows them, so the jobs read that one.

## An army goes overseas

`AI_AssignArmyTargets` (`0x0084DFC0`), from `AI_TargetScan`, for each region worth taking and each `CAIArmy`:

1. The army needs a hostile region to have more than 75 % of its strength (`0x0084E38D`-`0x0084E3CF`):
   `men / 1000 > brigades * 0.75 * 3.0`. The `3.0` is the constant `0x00E45620`.
2. It is not already in that region or one next to it, and has no enemy near.
3. `0x00828AB0`: the country has transports, and the defenders are at most four times what they can carry; or
   there is a way by land.
4. The nearest army that passes gets the region as its target (`AIArmy_SetTarget`, `0x0082C4D0`).

`AIArmy_MoveOverseas` (`0x008290F0`) then borrows fleets, walks to a port (`AIArmy_FindEmbarkProvince`,
`0x0082CAA0`), loads, and lands. Loading compares the transport capacity with the number of brigades, not of men.

With brigades of 1000 men, step 1 reads `brigades > brigades * 2.25`: never true. The other callers of
`AIArmy_SetTarget` do not start an invasion: they go home, clear the target, regroup, or pick another landing for an
army that is already at sea.

## Brigades and supply

`Province_GetSupplyLimit` (`0x004B3C40`, ESI = out) is in men x1000, and the attrition of a unit
(`Unit_GetAttrition`, `0x005D9310`) compares it with the men that are in the province (sum of `CSubUnit+0x3C`).
The AI compares it with brigades x 3 instead:

| function | what it decides |
|---|---|
| `0x0082C7F0` | whether the army can stop in a province |
| `AIArmy_FindEmbarkProvince` `0x0082CAA0` | the port to leave from; a penalty of 20 per thousand men over the limit |
| `AIArmy_ScoreProvince` `0x0082AEA0` | the province an army moves to next |
| `AIKing_PickGarrisonProvinces` `0x0084E9F0` | the provinces that get a garrison, until the brigades run out; at most 36 thousand men in each |
| `AI_UnitTargetScan` `0x00851BD0` | brigades moved between groups: from the ones over the limit to the ones with room |

With brigades of 1000 men all of these see a third of the real room.

## The other 3000s

Read, and not about the men of a brigade: `0x0081E5B0` (old ships replaced when a new one is three times better),
`0x005C8970` and `0x005CD900` (reinforcement and combat rates), `0x00847B60`, `0x008485F0`, `0x008569A0`,
`AI_ScoreDiplomaticTargets`, `0x005CF450`, `0x005B5BC0`.

One is: `0x004E7ED0` limits the brigades of a new rebel army to the supply limit / 3 (`0x004E812B`-`0x004E817A`). It is
a rule of the game, not a decision of the AI, and is not patched.

## Patch sites

`cp_ai_brigade_*` in [patch_sites.csv](../symbols/patch_sites.csv), all of `fix_ai_brigade_size`: 17 jumps and two
calls, all or none.

## Open questions

- In game: does the AI land with brigades of 1000 men, and how often?
- Who creates a `CAIArmyRequest` with an amount above 0. It is counted in thousands of real men, so it does not
  assume 3 (`0x00852FC0`).
- The limit of 36 thousand men per garrison (`0x0084E9F0`) means 36 brigades of 1000 men, not 12.
