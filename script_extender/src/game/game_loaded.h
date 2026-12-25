#pragma once

namespace se::game {

// Calls `handler` on the main thread each time a game is entered (a new one, a save, a multiplayer one),
// near the end of the load: every country and province is there, and no worker thread runs. For what a
// feature keeps in memory about a game. One hook for all of them; false when its site is not the expected
// one, logged under the name of `feature`.
using GameLoadedFn = void (*)();
bool on_game_loaded(const char* feature, GameLoadedFn handler);

} // namespace se::game
