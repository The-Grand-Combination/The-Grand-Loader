#include "features/interface/notice_popups/cut_text.h"

namespace cp::features::notice_popups {

std::string cut_text(const std::string& text, size_t length) {
    size_t end = text.find_last_of(" \n", length);
    end = end == std::string::npos ? length : end;
    while (end > 0 && (text[end - 1] == ' ' || text[end - 1] == '\n' || text[end - 1] == '\xA7')) {
        --end;
    }
    return text.substr(0, end) + "...";
}

} // namespace cp::features::notice_popups
