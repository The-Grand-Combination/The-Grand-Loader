# `fast_lender_sort`

## Source

`patch/src/features/performance/lender_sort.cpp` (the patch) and `lender_order.cpp` (the sort); tests in
`tests/test_lender_order.cpp`. Research: [re/systems/performance.md](re/systems/performance.md).

## Why

Each time a country borrows, `Country_TakeLoan` (`0x00522910`) copies the list of living countries and sorts it by
the money in their banks. That happens for every good a country cannot pay for, and each comparison follows two
pointers per country to read the money again. With the ~430 countries of GFM in 1830 the sort was 3.1 ms of a
~164 ms day (0.7 ms in TGC from 1836).

## How

- The call at `0x00522B24` goes to a sort that reads each country's money once and orders (money, country) pairs.
- If the countries and all the money are the same as in the previous call, the previous order is reused.
- The order is the game's, ties included: the algorithm is the exe's own (`std::sort` of its compiler), transcribed
  step by step. In the rare case where that sort would switch to a heap sort, the original runs.
- Integers only and no random numbers, so nothing changes for multiplayer; as with the other performance options,
  every player needs the same value for the lobby checksum.
- Checked outside the game against the exe's own function (mapped as data, not run as a game): 400,000 lists of 2 to
  1000 countries, many with equal amounts, no difference. 430 lenders, warm cache: 6.2 -> 2.5 us, without the reuse.

In the game (GFM 1830-1834, `sample_profiler` alone) the sort went from 3.0 ms/day to 0, with at most 0.6 added inside the
patch, shared with [`fast_lender_search`](fast-lender-search.md). With [`fast_region_scopes`](fast-region-scopes.md), GFM 1830-1833 without a
profiler: 156 / 165 / 163 / 158 -> 152 / 159 / 160 / 159 ms/day, one run each.
