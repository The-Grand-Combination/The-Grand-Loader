# `fix_migrant_culture`

## Source

`patch/src/features/stability/migrant_culture.cpp`.

## Why

Migrants who reach a province join an existing pop where one fits. The game looks for the same type, culture and
religion, then for the same class and culture, and then for the same type and any culture of the same *culture
group*. Joining a pop only adds to its size, so in that last case the migrants take its culture at once, however
many they are. A group could never settle where a related culture lived and its own did not. This is separate from
assimilation, which takes time and has its own conditions.

## How

- The last search (`0x004BA9F7` in `Province_MergeArrivals`) compares the cultures instead of their groups. It then
  finds nothing the earlier ones did not, and the game goes on to what it does for unrelated cultures: it makes a new
  pop of the migrants' culture. Later arrivals of that culture and class join it.
- It applies to all migration: within a country, to its colonies and from abroad.
- **Results change**, and every player of a multiplayer game needs the same value (`build_checksum` covers it).
- Normal assimilation is unchanged: a pop under 100 can still disappear within a month in a province with many pops.
- More small pops exist than in the unpatched game. What that costs late in a game has not been measured.
