# `fast_ai_target_scan`

## Source

`patch/src/features/performance/ai_target_scan.cpp`, with the list of enemies in `enemy_list.cpp` (shared with
[`fast_lender_search`](fast-lender-search.md)). Research: [re/systems/performance.md](re/systems/performance.md) and
[re/systems/wars.md](re/systems/wars.md).

## Why

Once a day, each AI country goes through every tag in `AI_TargetScan` (`0x0084B0F0`) and reads the relation object of the
pair to see whether the two are at war. The objects are scattered over the heap, so each read waits on RAM. In GFM in
1830-1834 the function's own code took 3.2 ms/day, 2.6 of it right after that read, even with
[`prefetch_ai_relations`](prefetch-ai-relations.md).

## How

- Before the loop starts (`0x0084B25B`), the countries on the AI country's own list of enemies (`country+0xDA8`) are
  marked in an array with one byte per country. The game rebuilds that list from the relations at every change.
- The test in the loop (`0x0084B290`) reads that byte instead of the relation. The rest of the loop is the game's.
- Once per game day the list of one country is compared with its relations. If they ever differ, the log says so and the
  marks are made from the relations for the rest of the session.
- `prefetch_ai_relations` has nothing left to prefetch and stays out.
- No random numbers and the same targets in the same order, so nothing changes for multiplayer; as with the other
  performance options, every player needs the same value for the lobby checksum.
- Checked outside the game against the exe's own loop (mapped as data, not run as a game): 28,800 scans over 1,440 random
  worlds, the same targets every time. 431 countries with the relations out of the cache: 16-23 -> 7-9 us per scan,
  without the prefetch in either.

In the game (GFM 1830-1834, `sample_profiler` alone, 1590 days each): 5.3 -> 3.2 ms/day with callees, own code 3.2 -> 0.7.
The daily check found no difference.
