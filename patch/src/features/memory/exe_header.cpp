#include "features/memory/exe_header.h"

#include <windows.h>

#include <cstddef>
#include <cstdint>
#include <cstring>

namespace cp::features {

namespace {

// The checksum of a PE file: its 16-bit words added with end-around carry, the checksum field counted as 0,
// plus the file size.
uint32_t pe_checksum(const std::string& image, size_t checksum_at) {
    uint32_t sum = 0;
    for (size_t i = 0; i < image.size(); i++) {
        if (i >= checksum_at && i < checksum_at + sizeof(DWORD)) {
            continue;
        }
        uint32_t byte = static_cast<unsigned char>(image[i]);
        sum += i % 2 == 0 ? byte : byte << 8;
        sum = (sum & 0xFFFF) + (sum >> 16);
    }
    return sum + static_cast<uint32_t>(image.size());
}

}  // namespace

ExeFlag set_large_address_aware(std::string& image) {
    IMAGE_DOS_HEADER dos;
    IMAGE_NT_HEADERS32 nt;
    if (image.size() < sizeof(dos)) {
        return ExeFlag::not_an_exe;
    }
    std::memcpy(&dos, image.data(), sizeof(dos));
    if (dos.e_magic != IMAGE_DOS_SIGNATURE || dos.e_lfanew < 0 || image.size() < sizeof(nt) ||
        static_cast<size_t>(dos.e_lfanew) > image.size() - sizeof(nt)) {
        return ExeFlag::not_an_exe;
    }
    size_t nt_at = static_cast<size_t>(dos.e_lfanew);
    std::memcpy(&nt, image.data() + nt_at, sizeof(nt));
    if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR32_MAGIC) {
        return ExeFlag::not_an_exe;
    }
    if (nt.FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) {
        return ExeFlag::already_set;
    }
    nt.FileHeader.Characteristics |= IMAGE_FILE_LARGE_ADDRESS_AWARE;
    std::memcpy(image.data() + nt_at, &nt, sizeof(nt));
    nt.OptionalHeader.CheckSum = pe_checksum(image, nt_at + offsetof(IMAGE_NT_HEADERS32, OptionalHeader) +
                                                        offsetof(IMAGE_OPTIONAL_HEADER32, CheckSum));
    std::memcpy(image.data() + nt_at, &nt, sizeof(nt));
    return ExeFlag::set_now;
}

}  // namespace cp::features
