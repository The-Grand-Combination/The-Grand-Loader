#include "features/memory/large_address.h"

#include <windows.h>

#include <cstdint>
#include <fstream>
#include <iterator>
#include <string>

#include "features/memory/exe_header.h"
#include "log.h"

// A 32-bit process gets 4 GB of address space on 64-bit Windows, instead of 2 GB, when its exe has
// IMAGE_FILE_LARGE_ADDRESS_AWARE in the PE header. The Steam 3.04 v2game.exe ships with it; this is for the
// others. Windows reads the flag when it creates the process, before any DLL of ours, so the file is changed
// and the next start has the memory.
//
// A running exe cannot be written, but it can be renamed: the changed copy is written next to it, v2game.exe
// becomes v2game_original.exe, and the copy takes its name. Any step that fails leaves v2game.exe as it was.
// No address of the game is used and no code is patched, so there is no row in patch_sites.csv.

namespace cp::features {

namespace {

bool process_has_flag() {
    const auto* base = reinterpret_cast<const unsigned char*>(GetModuleHandleW(nullptr));
    const auto* dos = reinterpret_cast<const IMAGE_DOS_HEADER*>(base);
    const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(base + dos->e_lfanew);
    return (nt->FileHeader.Characteristics & IMAGE_FILE_LARGE_ADDRESS_AWARE) != 0;
}

unsigned address_space_mb() {
    MEMORYSTATUSEX status{};
    status.dwLength = sizeof(status);
    if (!GlobalMemoryStatusEx(&status)) {
        return 0;
    }
    return static_cast<unsigned>((status.ullTotalVirtual + 0xFFFFF) >> 20);
}

// Writes `data` to a new file and flushes it to the disk; on failure returns false with the error in `error`.
bool write_file(const std::wstring& path, const std::string& data, DWORD& error) {
    HANDLE file =
        CreateFileW(path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        error = GetLastError();
        return false;
    }
    DWORD written = 0;
    bool ok = WriteFile(file, data.data(), static_cast<DWORD>(data.size()), &written, nullptr) &&
              written == data.size() && FlushFileBuffers(file);
    error = ok ? 0 : GetLastError();
    CloseHandle(file);
    return ok;
}

}  // namespace

void install_large_address(const Config& config) {
    unsigned space = address_space_mb();
    if (process_has_flag()) {
        logf("large_address_aware: v2game.exe has the flag already, %u MB of address space", space);
        return;
    }
    if (!config.large_address_aware) {
        logf("large_address_aware: disabled (v2game.exe lacks the flag, %u MB of address space)", space);
        return;
    }

    // All three end in .exe: Windows does not redirect those to a per-user copy when the folder is protected.
    const std::wstring folder = std::wstring(host().game_dir) + L"\\";
    const std::wstring exe = folder + L"v2game.exe";
    const std::wstring changed = folder + L"v2game_large_address.exe";
    const std::wstring original = folder + L"v2game_original.exe";

    std::string image;
    {
        std::ifstream in(exe, std::ios::binary);
        image.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
    }
    switch (set_large_address_aware(image)) {
    case ExeFlag::not_an_exe:
        log_off("large_address_aware: v2game.exe could not be read as a 32-bit exe, off");
        return;
    case ExeFlag::already_set:
        logf("large_address_aware: v2game.exe has the flag now, but this run started without it (%u MB of "
             "address space); start the game again",
             space);
        return;
    case ExeFlag::set_now:
        break;
    }

    DWORD error = 0;
    if (!write_file(changed, image, error)) {
        DeleteFileW(changed.c_str());
        log_off("large_address_aware: cannot write in the game folder (error %lu), off; run the game once as "
                "administrator",
                error);
        return;
    }
    if (!MoveFileExW(exe.c_str(), original.c_str(), MOVEFILE_REPLACE_EXISTING)) {
        error = GetLastError();
        DeleteFileW(changed.c_str());
        log_off("large_address_aware: cannot rename v2game.exe (error %lu), off", error);
        return;
    }
    if (!MoveFileExW(changed.c_str(), exe.c_str(), 0)) {
        error = GetLastError();
        if (MoveFileExW(original.c_str(), exe.c_str(), 0)) {
            DeleteFileW(changed.c_str());
            log_off("large_address_aware: cannot replace v2game.exe (error %lu), off", error);
        } else {
            log_off("large_address_aware: v2game.exe could not be put back (error %lu): rename "
                    "v2game_original.exe to v2game.exe",
                    GetLastError());
        }
        return;
    }
    logf("large_address_aware: active, flag added to v2game.exe (the old file is v2game_original.exe); "
         "this run has %u MB of address space, the next start has more",
         space);
}

}  // namespace cp::features
