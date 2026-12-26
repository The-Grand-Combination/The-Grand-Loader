# `fast_goods_pools`

## Source

`patch/src/features/performance/goods_pools.cpp` (the patch) and `goods_pool_loops.cpp` (the loops); tests in
`tests/test_goods_pools.cpp`. Research: [re/systems/performance.md](re/systems/performance.md).

## Why

Stockpiles, needs and factory inputs are goods pools: one byte per good that says where its value is, or 0 when
the pool does not hold it. The game's loops look at every good of the mod (53 in TGC) one by one, although most
pools hold a few. In a sampled 1836-1844 game five of these loops took ~6.8 ms of a ~144 ms day, plus the 64-bit
multiplications they call.

## How

The five functions are replaced as a whole:

| function | does |
|---|---|
| `0x0047DCA0` `Stockpile_SubtractArtisanFactory` | `dst -= src` |
| `0x0047DC20` `Buffer_AccumulateIndexedValue` | `dst += src` |
| `0x0047E220` `GoodsPool_AddScaled` | `dst += src * factor` |
| `0x0047E3E0` `ScaledDotProduct` | sum of `a * b` (the price of a pool) |
| `0x0047E040` `GoodsPool_ClampTo` | `pool = min(pool, limit)` |

- 16 goods are compared with zero at once (SSE2), and only the others are visited.
- The results are the same bit for bit: same goods, same ascending order, same 64-bit integer arithmetic. A good
  that is missing in `dst` is still appended by the game's own code. Nothing changes for multiplayer; as with the
  other performance options, every player needs the same value for the lobby checksum.
- Checked outside the game against the exe's own five functions (mapped as data, not run as a game): 2.3 million
  random calls, no difference. ns per call, original -> replacement, 53 goods, warm cache, ~10 ns of test overhead
  in both:

| goods in use | subtract | add | add_scaled | dot | clamp |
|---|---|---|---|---|---|
| 4 | 45 -> 30 | 42 -> 30 | 46 -> 27 | 46 -> 25 | 39 -> 23 |
| 12 | 73 -> 31 | 67 -> 31 | 130 -> 41 | 125 -> 37 | 70 -> 30 |
| 24 | 143 -> 40 | 140 -> 45 | 261 -> 61 | 264 -> 58 | 145 -> 44 |
| 53 (all) | 72 -> 80 | 72 -> 80 | 310 -> 100 | 262 -> 99 | 60 -> 75 |

A pool that holds every good is the one case where three of the loops get slower, by 8-15 ns. In the game
(TGC from 1836, `sample_profiler = 1`) the five loops and their multiplications went from 7.5 to 4.3 ms/day.
