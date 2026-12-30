#pragma once

#include <cstdint>

// The body and the window of events, for the features that add a keyword to them.
// docs/re/systems/events.md ("Body keywords", "Event window").

namespace se::game {

// Offered every `key = value` of an event's body, with the parser on the value; true when it was theirs, so
// that the game does not see it. Events may be read off the main thread.
using EventKeyHandler = bool (*)(uintptr_t event, uintptr_t parser, int token);

// `before` runs before the window of an event is built (EventWindow_ctor), `after` with the new CEventWindow.
// Either may be null. Main thread.
struct EventWindowHandler {
    void (*before)(uintptr_t event);
    void (*after)(uintptr_t event_window);
};

// Each hooks the game on its first use; false when the site is not the expected one.
bool add_event_key(EventKeyHandler handler);
bool add_event_window(EventWindowHandler handler);

constexpr uint32_t kEventWindowWindow = 0x04; // the GUI window
constexpr uint32_t kEventWindowEvent = 0x0C;

} // namespace se::game
