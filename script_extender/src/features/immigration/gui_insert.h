#pragma once

#include <string>

namespace se::features::immigration {

// `gui`, a mod's interface/province_interface.gui, with the button and the window of `parts` (the submod's
// interface/direct_immigration.txt) in it:
// - the button in province_view_header, one button's width left of national_focus and at its height; the controls
//   left of that (state_modifiers, slave_state_icon, colony_button) move left by the same width;
// - the window in province_view, after national_focus_window.
// Empty when it cannot be done, with the reason in `why`: a control is missing, or the button is there already.
// Needs no game: tests/ covers it.
std::string insert_window(const std::string& gui, const std::string& parts, std::string& why);

} // namespace se::features::immigration
