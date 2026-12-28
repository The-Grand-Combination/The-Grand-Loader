#pragma once

namespace se::game {

// Calls `handler` on the main thread each time a game is entered (a new one, a save, a multiplayer one),
// near the end of the load: every country and province is there, and no worker thread runs. For what a
// feature keeps in memory about a game. The hooks are shared; false when a site is not the expected one
// (new games and saves have one each), logged under the name of `feature`.
using GameLoadedFn = void (*)();
bool on_game_loaded(const char* feature, GameLoadedFn handler);

} // namespace se::game
