#pragma once

#include <string>

namespace cp::features {

enum class ExeFlag {
    not_an_exe,  // not a 32-bit PE file; `image` is unchanged
    already_set,
    set_now,
};

// Sets IMAGE_FILE_LARGE_ADDRESS_AWARE in the bytes of a 32-bit exe file and makes the header checksum match.
ExeFlag set_large_address_aware(std::string& image);

}  // namespace cp::features
