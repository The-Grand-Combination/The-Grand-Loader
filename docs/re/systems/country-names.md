# Country names and adjectives

Source: this repo's session of 2026-12-24.

## Summary

- The game localises every country's name and adjective once, at load, into two tables by government and
  country index: `g_countryNames` (`0x0125DD4C`) and `g_countryAdjectives` (`0x0125DCD8`). **[C]**
- Each table is read by one function, so three entries cover every name and adjective the game shows. **[C]**
- Text written out in a localisation file (not `$COUNTRY$` and the like) does not come from here.

## Entry points

| VA | function | registers and stack |
|---|---|---|
| `0x0055DD40` | `Country_GetName` | EAX = country ref `{tag, index}`, ESI = out; 394 calls |
| `0x0055C8A0` | `Country_NameByIndex` | EAX = out, `(tag, index)` |
| `0x0055C910` | `Country_NameForGovernment` | ECX = out, `(government, tag, index)` |
| `0x0055DD70` | `Country_GetAdjective` | EAX = country ref, ECX = out; 30 calls |
| `0x0055CA60` | `Country_AdjectiveByIndex` | ESI = out, `(tag, index)` |

All build a `std::string` in uninitialised memory, return it in EAX and leave the stack arguments to the
caller. **[C]**

## Flow

1. `Country_GetName` -> `Country_NameByIndex`, which takes the government from `[country+0xBD0]+0x40`.
2. An index below `g_tableCountries` (`0x00F20BF8`) -> `Country_NameForGovernment` copies
   `g_countryNames[government][index]`. A row too short falls back to
   `g_countryNamesByTag` (`StringMap_FindOrInsert`, `0x0055CE50`); adjectives have `g_countryAdjectivesByTag`.
3. Any other index -> `Country_RegionName` (`0x0055CBD0`): a name built from the text `REGION`. **[I]**

`Country_NameForGovernment` is also called directly at `0x006CE381` and `0x006DE6D4`. **[C]**

## `change_country_name` (Script Extender)

`script_extender/src/features/change_country_name.cpp`. The choice is kept as the country flag
`se_name_<key>`, as `change_flag` does ([flags.md](flags.md)); the shared part is `game/country_choice.cpp`.

- `se_change_country_name`, `se_change_country_name_government`, `se_change_country_name_adjective`: the
  three entries build the chosen text in the same `out`, or go to the original.
- The name is the text of `<key>` (the key itself without one), the adjective the text of `<key>_ADJ` (the
  government's adjective without one).
- The texts are cached per country index and read again when the flag tree changes, after the effect, and
  after a load (`se_change_country_name_finalize`).

## Open questions

1. Whether any window keeps a name it already shows until it is opened again.
2. What country `+0x15EC` holds exactly (`Country_RegionName`).
