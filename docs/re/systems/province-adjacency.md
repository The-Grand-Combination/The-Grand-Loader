# Province adjacency

Which provinces are neighbours, how the game loads that, and what the kinds of border mean. Found on 2026-12-25
while checking `has_empty_adjacent_province` ([triggers.md](triggers.md)). Names and addresses in `symbols/`
(`Map_*Adjacenc*`, `CProvinceGeography_ctor`, `Map_IsSeaProvince`, struct row `CProvince+0x5C`).

## Summary

- Every province, land or sea, has a list of its neighbours; each pair is listed on both sides. **[C]**
- Sea provinces are ordinary entries of that list. Whoever wants land only must test the land flag. **[C]**
- Each entry has a kind of border. Kind 1 is a strait, **not** a land border: land borders are 0 and 2. **[C]**

## Entry (0x24 bytes)

The vector is at geography (`CProvince+0x5C`) `+0xC8` / `+0xCC`.

| offset | meaning | conf |
|---|---|---|
| `+0x00` | kind of border | C |
| `+0x04` | the neighbour's province id | C |
| `+0x08` | the province it goes through (the `Through` column of `adjacencies.csv`; the sea of a strait) | C |
| `+0x0C` | the `Data` column | I |
| `+0x10` | distance x1000 | I |
| `+0x14`..`+0x20` | two map points | I |

| kind | `Type` in `adjacencies.csv` | what it is |
|---|---|---|
| 0 | anything else (`land`) | plain border, land or sea |
| 1 | `sea` | strait: the two provinces do not touch |
| 2 | `river` | border on a river |
| 3 | `canal` | canal |
| 4 | `impassable` | border that cannot be crossed |

The names are the strings `Map_LoadAdjacenciesCsv` compares with. **[C]** Checked against the unmodded map: of the
7088 land entries of kind 2 all touch in `provinces.bmp`, of the 122 of kind 1 only 6 do. A river of `rivers.bmp`
runs on 69% of the kind 2 borders and 23% of the kind 0 ones; the code that sets kind 2 from the map was not
found. **[I]**

## Land or sea

`CProvinceGeography_ctor` sets the land flag (`+0x2A`) to "not in the sea table", a byte per province id at
`CMap+0x2224` (`Map_IsSeaProvince` reads the same table). **[C]** That it is filled from `sea_starts` of
`default.map` is **[I]**.

## Loading (in `0x00497720`)

1. `Map_LoadAdjacencyCache` reads `cache/adjacencies.bin`. When it is missing, or the map's byte `+0x28` is set,
   `Map_BuildAdjacencies` makes the list from the map's pixels instead. **[C]**
2. `Map_LoadAdjacenciesCsv` runs in both cases: it changes the entry of a pair already listed, else adds one on each
   side. **[C]**
3. `Map_SaveAdjacencyCache` writes the cache later in the same function, so after the CSV. **[C]** order; only
   when the list was rebuilt **[I]**.

So a line added to `adjacencies.csv` works with an old cache, but one that is removed may live on in it until the
cache is deleted. **[I]**

**File:** for each province id from 0, an `i32` count and that many 0x24-byte entries, as in memory. **[C]**

## Open questions

- What sets kind 2, and the meaning of the map points.
- The Script Extender's `game::neighbours` keeps only kind 1 (see [../log.md](../log.md), 2026-12-25).
