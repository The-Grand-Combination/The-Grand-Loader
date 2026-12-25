# `sync_world_rng`

## Source

`patch/src/features/multiplayer/world_rng.cpp`; reverse engineering in
[re/systems/multiplayer.md](re/systems/multiplayer.md), "Random number generators".

## Why

Besides the global generator that the daily check watches, the world object carries its own
MT19937, seeded from the clock when the world is created and never written to the save. Two machines
therefore never share it, and the `world_rng` element of the state checksum differed on day 2 of the
first two-instance test. It is read by code that every machine runs in lockstep: the daily roll that
decides whether an AI country thinks today, and the roll by which an AI country accepts or refuses a
diplomatic proposal. It is also read by code that runs on one machine only:
the AI's per-frame jobs on the host, and the tooltip of a diplomatic action and the war goal, peace and
crisis dialogs, which run the very same acceptance roll locally. So in vanilla the AI's diplomatic answers drift apart between players from
the first day, and hovering a tooltip moves one machine's generator further.

## How

- The twenty call sites that draw from the world generator are redirected to one dispatcher. While the
  session manager is executing a command (its "executing" flag covers every command, the hourly tick
  with the whole `DayTick` included) all machines run the same code in the same order, and the draw is
  taken from the global generator and counted like the game's own draws, so the daily check covers it.
  Outside command execution (AI frame jobs, tooltips) the draw comes from a private generator seeded
  from the clock, which no longer matters to anyone else.
- During a long day the game draws a frame from inside the tick, with the "executing" flag still set.
  That frame updates the dialogs open on this machine only, so its draws also come from the private
  generator; otherwise a peace dialog open on one player's screen could move the shared one. Found by
  adrunkhuman ([PR #2](https://github.com/The-Grand-Combination/The-Grand-Loader/pull/2)). If that call
  site is not recognised, the whole option stays off.
- The dispatcher keeps every register the callers rely on, the SSE registers included: the game's
  optimiser knows the original draw leaves them alone, and some callers keep floating-point values in
  them across it.
- The first draw of each site inside a command is logged. In a multiplayer game, a site that
  appears in the host's log and not in a client's is host-only code drawing in lockstep, which the
  dispatcher's rule gets wrong; the logs of a test game show whether that ever happens.
- The world generator itself is left alone; nothing reads it any more. A Lua function the game
  registers, `GetAIRand`, also draws from it, but no Lua file of the game or of the installed mods
  calls it.
- Single-player results change: the AI's daily timing and diplomatic answers now come from the
  global sequence. Every player of a multiplayer game must use the same value.
