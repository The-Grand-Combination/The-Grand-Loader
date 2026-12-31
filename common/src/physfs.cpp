#include "tgl/support/physfs.h"

#include <windows.h>

namespace tgl {

namespace {

using OpenFn = void*(__cdecl*)(const char*);
using LengthFn = long long(__cdecl*)(void*);
using ReadFn = long long(__cdecl*)(void*, void*, unsigned, unsigned);
using WriteFn = long long(__cdecl*)(void*, const void*, unsigned, unsigned);
using CloseFn = int(__cdecl*)(void*);
using DeleteFn = int(__cdecl*)(const char*);

constexpr long long kMaxFile = 64 << 20;

template <typename Fn> Fn exported(const char* name) {
    return reinterpret_cast<Fn>(GetProcAddress(GetModuleHandleW(nullptr), name));
}

} // namespace

std::vector<char> read_physfs(const std::string& path) {
    auto open = exported<OpenFn>("PHYSFS_openRead");
    auto length = exported<LengthFn>("PHYSFS_fileLength");
    auto read = exported<ReadFn>("PHYSFS_read");
    auto close = exported<CloseFn>("PHYSFS_close");
    std::vector<char> data;
    void* handle = open && length && read && close ? open(path.c_str()) : nullptr;
    if (!handle) {
        return data;
    }
    long long size = length(handle);
    if (size > 0 && size < kMaxFile) {
        data.resize(static_cast<size_t>(size));
        if (read(handle, data.data(), 1, static_cast<unsigned>(size)) != size) {
            data.clear();
        }
    }
    close(handle);
    return data;
}

bool write_physfs(const std::string& path, std::string_view data) {
    auto open = exported<OpenFn>("PHYSFS_openWrite");
    auto write = exported<WriteFn>("PHYSFS_write");
    auto close = exported<CloseFn>("PHYSFS_close");
    void* handle = open && write && close ? open(path.c_str()) : nullptr;
    if (!handle) {
        return false;
    }
    auto size = static_cast<unsigned>(data.size());
    bool written = write(handle, data.data(), 1, size) == static_cast<long long>(size);
    return close(handle) != 0 && written;
}

bool delete_physfs(const std::string& path) {
    auto remove = exported<DeleteFn>("PHYSFS_delete");
    return remove && remove(path.c_str()) != 0;
}

} // namespace tgl
