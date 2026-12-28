# Migration

Source: this repo's session of 2026-12-24.

## Summary

- Pops move in two steps: once a month each pop sets aside how many of it leave, and `Country_DailyUpdate`
  settles them. The first is decided by the *chance* blocks of `pop_types.txt`, the second by
  `migration_target` of the pop's own type. **[C]**
- There are three ways: within the country, to its colonies, to another country. **[C]**
- Everything runs in the lockstep simulation. The chances are computed on worker threads. **[C]**

## Entry points

| VA | function | registers and stack |
|---|---|---|
| `0x00685780` | `Pops_ProcessRange` | body of the parallel loop over provinces |
| `0x00958DF0` | `Pop_DailyChances` | EAX = pop |
| `0x00963E50` | `Pop_InternalMigrants` | EDI = pop, EDX = scope |
| `0x00964150` | `Pop_ColonialMigrants` | stdcall `(pop, scope)` |
| `0x00963FA0` | `Pop_Emigrants` | `(pop)`, EDX = scope |
| `0x00957EA0` | `Pop_MonthlyUpdate` | moves what was counted |
| `0x005091A0` | `Country_DailyUpdate` | settles the internal and colonial migrants |
| `0x004BA430` | `Migration_Distribute` | ECX = province, `(pop, count)` |

## Flow

1. **The counts** (`Pop_DailyChances`, a share of the pops each day). Chance tables of `g_popTypeDb`: **[C]**

   | way | table | only for | count |
   |---|---|---|---|
   | internal | `+0x1C` `migration_chance` | states that are not colonial | `pop+0x1A0` |
   | colonial | `+0x10C` `colonialmigration_chance` | countries with colonies | `pop+0x1A4` |
   | abroad | `+0x13C` `emigration_chance` | civilized countries, non-colonial states, overseas cultures | `pop+0x1A8` |

   The other tables are `+0x4C` `promotion_chance`, `+0x7C` `demotion_chance`, `+0xAC` `conversion_chance` and `+0xDC`
   `assimilation_chance`. Each is a `CAdditiveMTTH` (0x30 bytes): it adds up the factors of the modifiers that hold, and
   those inside its groups, and multiplies by the base. No early exit but the one inside each modifier. **[C]**

   Each function calls the table's slot 6, loads the result (thousandths) with `MOV EAX,[ESP+n]; CDQ`, and
   returns `size x chance x (1 + immigrant_push) x IMMIGRATION_SCALE`, or 0 when the chance is negative.
   A pop under 100 without a job for its type leaves whole when the chance is not negative. **[C]**
2. **Leaving** (`Pop_MonthlyUpdate`). Internal migrants go to a temporary pop in `country+0x34`, colonial ones
   in `country+0x44`. For emigrants every country gets a `country_migration_target` score (`+0x1438`), one of
   the best three is drawn, and they join *its* `+0x34` list: arrivals from abroad are settled as internal
   migrants of the country they chose. **[C]**
   Each pop gets a temporary pop of its own in `+0x34` (an empty one is reused), but in `+0x44` those of the
   same type, culture and religion are merged, and `+0x64`, the province they come from, is then the last
   one's. **[C]**
3. **Settling** (`Country_DailyUpdate`, two loops, one per list). For each temporary pop every owned province
   gets a score in `province+0x308`: **[C]**
   - `migration_target` of the type (`type+0xB4` times the factor of each modifier whose conditions hold) x 100,
   - x (1 + the state's modifier), x (1 + `immigrant_attract` of the province).
   - -10000 = excluded: colonial state for the internal list and the reverse, not the state capital for a type
     with `type+0x3EC`, another continent for a culture that is not overseas (colonial list).
   Positive scores are added up in 32 bits, the provinces sorted, and the migrants shared out in proportion.
   Shares of 10 or fewer go together to one of the provinces drawn at random. Each share is one call of
   `Migration_Distribute`, which adds it to the arrivals of the province (`+0x30C`). **[C]**

   The conditions are evaluated at `0x00509865` for every temporary pop x every owned province x every modifier, in
   script order, until one makes the factor 0 or less; a modifier stops at its first false condition. **[C]** That is
   0.75 ms/day in 1836-1839 and 16.1 in 1960-1961 (sampled). **[M]** A condition that walks the country's
   provinces makes it provinces x provinces for each pop, so it belongs last in its modifier.

4. **Arriving** (`Province_MergeArrivals`, `0x004BA780`, once a day per province). Each group in `+0x30C` joins the
   first pop it finds, or gets a new one: **[C]**
   1. same type, culture and religion;
   2. same strata and culture, any type but slaves;
   3. same type and same culture *group*, whatever the culture or religion: the migrants become that culture;
   4. a new pop.
   A pop that has reached `type+0x30` takes nobody. The size of the group plays no part: without a pop of
   its culture and strata at the destination, a group of any size is absorbed by a related culture.

A pop under 100 may then assimilate whole in one month (`Pop_AssimilationAmount`, `0x0095AD40`), when the province
has at least 1.25 pops per pop type; in other provinces it loses at least 1 a month. **[C]**

## Administration

- `Country_AdministrativeEfficiency` (`0x00532C90`) = bureaucrats / share needed, at most 1. The share
  needed (`Country_NeededBureaucrats`, `0x00532EA0`) = `MAX_BUREAUCRACY_PERCENTAGE` + the sum of
  `administrative_multiplier` of the administrative reforms x `BUREAUCRACY_PERCENTAGE_INCREMENT`. **[C]**
- National focuses (`Country_UpdateNationalFocuses`, `0x0050B8F0`): primary and accepted pops /
  `NATIONAL_FOCUS_DIVIDER`, from 1 to `max_national_focus`, in `country+0x1488`. **[C]**

## Patch: `fix_migrant_culture`

`cp_migrant_culture` (Performance Patch): the third pass of step 4 compares cultures instead of culture groups, so it
finds nothing and the arrivals get a pop of their own.

## Patch: `direct_immigration`

`se_direct_immigration_*` in `patch_sites.csv`; code in
`script_extender/src/features/direct_immigration.cpp` (install) and `features/immigration/` (`choices`,
`simulation`, `cost`, `window`, `options`, `arrows`).

- **State:** one country flag per choice, `se_di_<a|e>_<province>_<target>`, so saves carry it. In force while
  the country owns that province, and for it alone. For the types with `type+0x3EC` a province that attracts
  them stands for the capital of its state, the only place the engine settles them.
- **Order:** `CConquerProvinceCommand`, which vanilla registers and never sends, with bit 30 set in its
  province field. Every check is repeated when it executes, on every machine.
- **Limit:** two choices per national focus the country has. The focuses are not used up.
- **Chance**, added in thousandths:

  | pop | internal | colonial | abroad |
  |---|---|---|---|
  | of a group its province sends away | +1500, x2 | +2000, x2 | -5000 |
  | others in that province | -3000 | -3500 | -5000 |
  | of that group, in a province not chosen | never | never | never |
  | of a group its own province attracts | never | never | never |

  The colonial way opens only when a colonial province attracts the group, and the internal one closes when only
  colonial provinces do (-5000).
- **Score:** a province that attracts the group gets the larger of its score and the type's plain factor, x2.5;
  while one can be reached, every other province gets 0, as does a province that sends the group away.
- **Clearing:** operation 2 of the order removes the choices of a province, 3 those of the country.
- **Arrows** (`immigration/arrows.cpp`, display only): the calls of `Migration_Distribute` and
  `Country_AddColonialMigrants` are noted for the local player's country when a choice explains the transfer.
  The 64 largest transfers of the last 31 days in the whole country are
  always on the map, updated weekly and when a choice changes ([map-modes.md](map-modes.md), "Arrows"). They are not saved: after a load they come back as pops move.
- **Cost:** each choice adds `direct_immigration_admin` percent to the cost of the administration spending
  ([economy.md](economy.md), "Budget spending").
- **Effect:** proportional to the share of the administration spending paid (`CDistributionSetting+0x08`), the tables
  above being 100%. The chance to leave is interpolated from vanilla's. What attracts uses 1 - (1 - share)^3 instead
  (25% spent: 57%, 50%: 87%): that part of the groups of migrants is directed, picked by a hash of day, origin,
  culture and pop type (no random draw), the rest settle as in vanilla, and the group stays in a province that
  attracts it to the same degree. Attraction only redirects those who leave anyway, so in a straight line it
  showed only near 100% (user, 2026-12-25), while encouraged emigration is strong at any spending.

## Open questions

- The arrows work in game (user, 2026-12-24). Not tested yet: the choices per province, the weights, saves and
  multiplayer.
- The choices are read again whenever `set_country_flag` or `clr_country_flag` runs on a `se_di_` flag, so a script
  that does it acts at once and alike on every machine. Not tested in game.
