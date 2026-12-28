#include "features/memory/exe_header.h"

#include <windows.h>

#include <cstring>
#include <string>

#include "test.h"

// The Large Address Aware flag put into the bytes of an exe.

namespace {

using cp::features::ExeFlag;
using cp::features::set_large_address_aware;

constexpr size_t kNtAt = 0x80;

std::string small_exe(WORD characteristics) {
    IMAGE_DOS_HEADER dos{};
    dos.e_magic = IMAGE_DOS_SIGNATURE;
    dos.e_lfanew = kNtAt;
    IMAGE_NT_HEADERS32 nt{};
    nt.Signature = IMAGE_NT_SIGNATURE;
    nt.FileHeader.Characteristics = characteristics;
    nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR32_MAGIC;
    std::string image(0x401, '\x7F');  // an odd size: the last byte is a word of its own
    std::memcpy(image.data(), &dos, sizeof(dos));
    std::memcpy(image.data() + kNtAt, &nt, sizeof(nt));
    return image;
}

IMAGE_NT_HEADERS32 headers(const std::string& image) {
    IMAGE_NT_HEADERS32 nt;
    std::memcpy(&nt, image.data() + kNtAt, sizeof(nt));
    return nt;
}

}  // namespace

TEST(exe_header_sets_only_the_flag_and_the_checksum) {
    const std::string before = small_exe(0x0102);
    std::string image = before;
    CHECK(set_large_address_aware(image) == ExeFlag::set_now);
    IMAGE_NT_HEADERS32 nt = headers(image);
    CHECK(nt.FileHeader.Characteristics == 0x0122);
    CHECK(nt.OptionalHeader.CheckSum != 0);
    nt.FileHeader.Characteristics = 0x0102;
    nt.OptionalHeader.CheckSum = 0;
    std::memcpy(image.data() + kNtAt, &nt, sizeof(nt));
    CHECK(image == before);
}

TEST(exe_header_leaves_an_exe_that_has_the_flag) {
    const std::string before = small_exe(0x0122);
    std::string image = before;
    CHECK(set_large_address_aware(image) == ExeFlag::already_set);
    CHECK(image == before);
}

TEST(exe_header_refuses_what_is_not_a_32_bit_exe) {
    std::string empty;
    CHECK(set_large_address_aware(empty) == ExeFlag::not_an_exe);
    std::string text(0x400, 'x');
    CHECK(set_large_address_aware(text) == ExeFlag::not_an_exe);
    std::string cut = small_exe(0x0102).substr(0, kNtAt + 8);
    CHECK(set_large_address_aware(cut) == ExeFlag::not_an_exe);
    std::string wide = small_exe(0x0102);
    IMAGE_NT_HEADERS32 nt = headers(wide);
    nt.OptionalHeader.Magic = IMAGE_NT_OPTIONAL_HDR64_MAGIC;
    std::memcpy(wide.data() + kNtAt, &nt, sizeof(nt));
    CHECK(set_large_address_aware(wide) == ExeFlag::not_an_exe);
}
