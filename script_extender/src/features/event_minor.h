#pragma once

#include "config.h"

namespace se::features {

// event_minor: an event with `minor = yes` in its body does not open its window and does not pause the game.
// A small notice with its title and the start of its text appears above the minimap; a click opens the
// event's own window, which is then like any other. Not clicked for event_minor_seconds of running game, the
// event takes one of its options at random. Without the plugin the line is only logged as an unexpected key
// and the event is a normal one.
void install_event_minor(const Config& config);

} // namespace se::features
