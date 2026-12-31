#pragma once

#include <string_view>

namespace cp::features::mod_message_settings {

// N of the comment `# cp_message_settings = N` in a message settings file; 0 = there is none.
int settings_version(std::string_view text);

} // namespace cp::features::mod_message_settings
