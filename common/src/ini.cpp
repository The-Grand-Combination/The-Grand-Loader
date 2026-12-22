#include "tgl/support/ini.h"

#include <charconv>

namespace tgl::ini {

std::string_view trim(std::string_view s) {
    constexpr std::string_view kBlank = " \t\r\n";
    size_t begin = s.find_first_not_of(kBlank);
    return begin == std::string_view::npos ? std::string_view()
                                           : s.substr(begin, s.find_last_not_of(kBlank) - begin + 1);
}

bool parse_line(std::string_view raw, Line& out) {
    std::string_view line = trim(raw);
    if (line.empty() || line.front() == ';' || line.front() == '#' || line.front() == '[') {
        return false;
    }
    size_t eq = line.find('=');
    out.has_value = eq != std::string_view::npos;
    out.key = trim(line.substr(0, eq));
    out.value = out.has_value ? trim(line.substr(eq + 1)) : std::string_view();
    return true;
}

bool parse_int(std::string_view value, int& out) {
    const char* end = value.data() + value.size();
    auto result = std::from_chars(value.data(), end, out);
    if (result.ec != std::errc{}) {
        return false;
    }
    std::string_view rest = trim(std::string_view(result.ptr, static_cast<size_t>(end - result.ptr)));
    return rest.empty() || rest.front() == ';' || rest.front() == '#';
}

std::string_view parse_text(std::string_view value) { return trim(value.substr(0, value.find('#'))); }

std::string canonical(std::string_view value) {
    int number = 0;
    std::string_view text = trim(value);
    return parse_int(text, number) ? std::to_string(number) : std::string(parse_text(text));
}

}  // namespace tgl::ini
