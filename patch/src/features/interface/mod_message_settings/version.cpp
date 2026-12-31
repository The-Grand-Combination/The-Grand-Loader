#include "features/interface/mod_message_settings/version.h"

#include <charconv>

namespace cp::features::mod_message_settings {

namespace {

constexpr std::string_view kName = "cp_message_settings";

std::string_view without_spaces_before(std::string_view text) {
    size_t start = text.find_first_not_of(" \t");
    return start == std::string_view::npos ? std::string_view() : text.substr(start);
}

// Takes `prefix` off the start of `text`, spaces before it included.
bool take(std::string_view& text, std::string_view prefix) {
    std::string_view rest = without_spaces_before(text);
    if (rest.substr(0, prefix.size()) != prefix) {
        return false;
    }
    text = rest.substr(prefix.size());
    return true;
}

} // namespace

int settings_version(std::string_view text) {
    while (!text.empty()) {
        size_t end = text.find('\n');
        std::string_view line = text.substr(0, end);
        text = end == std::string_view::npos ? std::string_view() : text.substr(end + 1);
        if (take(line, "#") && take(line, kName) && take(line, "=")) {
            line = without_spaces_before(line);
            int version = 0;
            std::from_chars(line.data(), line.data() + line.size(), version);
            return version > 0 ? version : 0;
        }
    }
    return 0;
}

} // namespace cp::features::mod_message_settings
