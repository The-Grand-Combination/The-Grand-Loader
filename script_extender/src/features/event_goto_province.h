#pragma once

#include "config.h"

namespace se::features {

// The button `goto_province_button` of an event's window moves the map to the event's province.
void install_event_goto_province(const Config& config);

} // namespace se::features
