#pragma once

#include <cstdint>

// The game's commands: docs/re/systems/diplomacy.md ("Commands"). What changes the world goes through one,
// so that every machine of a multiplayer game does it on the same tick.

namespace se::game {

// The network session commands are queued in, or 0 outside a running game.
uintptr_t command_session();

// Hands `command` (from the game's heap) to the session, which owns it from then on.
void post_command(uintptr_t session, uintptr_t command);

} // namespace se::game
