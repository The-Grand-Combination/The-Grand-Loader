# `large_address_aware`

## Source

`patch/src/features/memory/large_address.cpp` (the files) and `exe_header.cpp` (the header).

## Why

The game is a 32-bit program. On 64-bit Windows such a program gets 4 GB of address space when its exe has the Large
Address Aware flag, and 2 GB when it does not. Large mods can need more than 2 GB. This is what the "4 GB patch" tools do.

**The Steam 3.04 `v2game.exe` ships with the flag**: there the option changes nothing. It is for copies from
elsewhere that may lack it.

## How

Windows reads the flag when it starts the process, before any DLL of ours is loaded, so it cannot be turned on for the
game that is running. If the flag is missing, the patch changes the file, and **the next start** has the memory:

1. a copy of `v2game.exe` with the flag and a matching header checksum is written next to it;
2. `v2game.exe` is renamed to `v2game_original.exe`, and the copy takes its name.

Nothing else in the file changes. If a step fails, `v2game.exe` stays as it was. In a protected folder (`Program Files`)
the write fails until the game is run once as administrator. To undo it, set the option to 0, delete `v2game.exe` and
rename `v2game_original.exe` back.

It also runs on an exe that the rest of the patch refuses for not being the 3.04 one. The game's checksum does not
cover the exe, so players with and without the flag can play together.

The log has one line at each start with the address space the game got, for example
`large_address_aware: v2game.exe has the flag already, 4096 MB of address space`.
