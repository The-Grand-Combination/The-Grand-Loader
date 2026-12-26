# `fast_region_scopes`

## Source

`patch/src/features/performance/region_scopes.cpp`. Research: [re/systems/triggers.md](re/systems/triggers.md).

## Why

Some mods define a region with every land province and use it in conditions, such as "any province whose owner is
...". The game walks the whole region each time, also when only the owner matters. In GFM (3632 provinces) one
decision asks this for nearly every country, every day: 2.8 ms of a ~164 ms day. TGC has no such region.

## How

- `CRegionScopeTrigger::Evaluate` (vtable slot `0x00E30608`) is replaced. When the region has more provinces than
  there are countries and its first condition is an `owner = { ... }` block, that block is asked once per country.
- If no country passes, no province can, and the answer is no. If one passes, the game's own function decides.
- Only for blocks made of `AND`, `OR`, `NOT`, `primary_culture`, `vassal_of`, `war_with`, `tag` and `ai`: their
  answer depends on the owner alone, and evaluating them changes nothing. Anything else runs as before.
- Same answers, no random numbers, no state kept, so it also works on the worker threads of
  [`parallel_decisions`](parallel-decisions.md). Every player needs the same value for the lobby checksum.
- Checked outside the game against the exe's own function (mapped as data, not run as a game): 6,000 random
  conditions, 1,585 of them true, no difference. The block of GFM's decision, one country: 36 -> 0.8 us.

In the game (GFM from 1830, no profiler) the daily decision checks went from 4.99 to 2.70 ms/day on the game thread
(1500 and 1650 days, one run each).
