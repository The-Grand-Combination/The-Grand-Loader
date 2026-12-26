# `fast_lender_search`

## Source

`patch/src/features/performance/lender_search.cpp`. Research: [re/systems/performance.md](re/systems/performance.md)
and [re/systems/wars.md](re/systems/wars.md).

## Why

To know what a country can still borrow, `Country_BorrowableMoney` (`0x00522CF0`) goes through every living country.
For each one it reads the relation object of the pair, only to see whether the two are at war. There is one such
object per pair of countries, scattered over the heap, so each read waits on RAM. In GFM in 1830 (~430 countries) the
function was 3.6 ms of a ~164 ms day, about two thirds of it on that read (1.6 ms in TGC from 1836).

## How

- The loop at `0x00522DD9` is replaced. The countries at war come from the borrower's own list of enemies
  (`country+0xDA8`), which the game rebuilds from the relations each time a war is joined or left, and on load.
- The borrower's loans are looked through once, instead of once per lender. A lender that cannot matter is skipped
  before its bank is read, and a 64-bit division is done once for all the countries with the same modifier.
- Once per game day the list of one country is compared with its relations. If they ever differ, the log says so and
  the game's own loop runs for the rest of the session.
- `prefetch_relations` leaves out its prefetch for this scan, which no longer reads the relations.
- Integers only and no random numbers, so nothing changes for multiplayer; as with the other performance options,
  every player needs the same value for the lobby checksum.
- Checked outside the game against the exe's own function (mapped as data, not run as a game): 100,000 calls over
  10,000 random worlds of 2 to 1200 countries, no difference. About 440 countries with the relations out of the cache:
  58 -> 1.5 us per call. The game's gain is smaller, because there `prefetch_relations` already softened those reads.

In the game (GFM 1830-1834, `sample_profiler` alone, 1590 days), the function went from 4.2-4.4 ms/day, callees included,
to under 0.1. All the time spent inside the patch itself, which includes the replacements of this and of
[`fast_lender_sort`](fast-lender-sort.md), rose by about 0.6. The daily check found no difference.
