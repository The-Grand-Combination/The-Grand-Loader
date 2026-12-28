# `sync_world_rng`

## Source

`patch/src/features/multiplayer/world_rng.cpp`; reverse engineering in
[re/systems/multiplayer.md](re/systems/multiplayer.md), "Random number generators".

## Why

Besides the global generator that the daily check watches, the world object carries its own MT19937,
seeded from the clock when the world is created and never written to the save. Two machines therefore
never share it. One of its readers runs on every machine: the daily roll that decides whether a country
runs its AI update today. In vanilla that update runs on different days for different players, from the
first day on.

## How

- The roll is redirected to the global generator and counted like the game's own draws, so every machine
  gets the same number and the daily check covers it.
- The other nineteen places that draw from the world generator stay as they are. They run on one machine
  only: the AI's objects and frame jobs exist on the host, and the acceptance roll of a dialog or tooltip
  belongs to the player who has it open. What the AI decides there reaches the others as commands.
- Until 2026-12-27 those places were redirected too: a draw made while a command ran came from the shared
  generator. That was wrong for the host's AI objects, which are also created inside commands (the AI takes
  over a country whose player left, a country changes tag). The host drew and the clients did not, so the
  next day started from different positions.
- Single-player results change: the AI's daily timing now comes from the global sequence. Every player of a
  multiplayer game must use the same value and the same version of the patch.
