# `build_checksum`

## Source

`patch/src/features/multiplayer/build_checksum.cpp` (the hook) and `build_check.cpp` (the fingerprint;
`build_settings.cpp`: which settings count);
reverse engineering in [re/systems/checksum.md](re/systems/checksum.md) ("The letters and the lobby").

## Why

A multiplayer game stays in sync only if every player runs the same plugin DLLs with the same
settings. The game's checksum (the four letters in the main menu and the lobby) covers only the game
data files. Two players with the same mod but different Performance Patch or Script Extender builds
could join each other, and went out of sync later with no cause named.

## How

- After the game has loaded its data and summed the checksums of its files, the patch adds one more
  number to that sum: a fingerprint of the plugin files and settings. The letters are made from the
  sum, so they now change with the plugins. The lobby already refuses a player with other letters
  ("Other Version").
- The fingerprint covers:
  - the bytes of every DLL loaded from the game folder's `mod\` tree (the plugins) and of
    `dinput8.dll` (the loader). Other DLLs in the game folder, such as a `d3d9.dll` translation layer
    or an overlay, are left out.
  - the settings in the `.ini` next to each of those DLLs, sorted by key, read as the plugins read them:
    comments and spacing do not count. Options that act
    only on the local machine are left out: display, mouse, chat, the network wait, the flag atlases,
    worker thread count, and any key ending in `_log`, `_profiler` or `_profiling`.
  - the `.txt` files in the `common\` folder next to each of those DLLs (treaty CBs, partitions,
    interests), except the `.generated.txt` one the plugin writes itself.
  - whether a ticked mod turns the treaty system on (the Treaty System submod, or a mod that asks for it).
- The fingerprint is the same on two installations in different folders, with CRLF or LF inis.
- `the_grand_loader.log` shows the files covered and both checksums:
  `build_check: fingerprint XXXXXXXX over ...` and
  `build_checksum: checksum ABCD (game files) -> EFGH (with the plugin files and settings)`.
  The game's own "Checksum is" line still shows the letters of the game files alone.
- Every player must have the option on, or all off: a player with it off gets the vanilla letters.
- Four letters can collide: two different builds give the same letters about once in tens of
  thousands (the letters come from 16 bits of the sum).
- Single player: only the displayed letters change.
