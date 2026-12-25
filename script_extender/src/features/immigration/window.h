#pragma once

// The "Direct Immigration" window of the province view and the button that opens it. It only reads the
// choices and posts orders.

namespace se::features::immigration {

bool window_recognised();
bool hook_window(bool log);

} // namespace se::features::immigration
