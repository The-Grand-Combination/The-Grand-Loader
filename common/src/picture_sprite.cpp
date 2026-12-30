#include "tgl/support/picture_sprite.h"

#include <windows.h>

#include <cstring>
#include <map>
#include <utility>

#include "tgl/support/memory.h"

// A TexturedSprite (vtable 0x00E3ABE8, ctor 0x009C4B50) has a texture of its own (+0x1A8) and borrows the
// rest from a sprite type (+0x154, vtable 0x00E3F910): the type draws, with one quad for all its sprites.
//
//   type+0xA4 / +0xA8  width and height of the type's own picture: the size of the quad, and how much of the
//                      texture it shows (textures are padded to powers of two, the picture in the corner)
//   type+0x110         the scale the quad was last built for; the type's draw (0x00A28990) builds it again
//                      (vt slot 0x6C) when the sprite's differs, so one type serves sprites of many scales
//
// So a file of another size is cut or stretched. A sprite given a size here gets a copy of the vtable, one
// per size, in which the three functions that depend on the type's size run with ours in the type:
//
//   slot 0x28 (0x009C4E40)  draw: thiscall, six arguments, RET 0x18
//   slot 0x50 (0x00A20470)  mouse pick: thiscall (float x, float y, six more), RET 0x20, ST0 = 1 over it
//   slot 0xD8 (0x009C5060)  size x scale, {i16, i16}: also where the sprite's corner goes (0x00A1FEB0)
//
// Around the draw +0x110 is made invalid twice: ours is built with our size, the next sprite's with its own.

namespace tgl {

namespace {

constexpr uint32_t kSpriteVtable = 0x00E3ABE8;
constexpr uint32_t kSpriteVtableEnd = 0x00E3AD58; // the next vtable
constexpr uint32_t kTypeVtable = 0x00E3F910;
constexpr uint32_t kSpriteType = 0x154;
constexpr uint32_t kTypeWidth = 0xA4;
constexpr uint32_t kTypeHeight = 0xA8;
constexpr uint32_t kTypeBuiltScale = 0x110;
constexpr size_t kDrawSlot = 0x28 / 4;
constexpr size_t kPickSlot = 0x50 / 4;
constexpr size_t kSizeSlot = 0xD8 / 4;
constexpr size_t kSlots = (kSpriteVtableEnd - kSpriteVtable) / 4;
constexpr float kNoScale = -1.0f; // no sprite has it

using DrawFn = void(__fastcall*)(uintptr_t, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                 uint32_t);
using PickFn = float(__fastcall*)(uintptr_t, void*, uint32_t, uint32_t, uint32_t, uint32_t, uint32_t,
                                  uint32_t, uint32_t, uint32_t);
using SizeFn = void*(__fastcall*)(uintptr_t, void*, void*);

struct SizedVtable {
    uintptr_t type_info; // the word before a vtable
    uintptr_t slots[kSlots];
    PictureSize size;
};

template <typename T> T& field(uintptr_t object, uint32_t offset) {
    return *reinterpret_cast<T*>(object + offset);
}

uintptr_t original(size_t slot) {
    return field<uintptr_t>(hooks::exe_va(kSpriteVtable), static_cast<uint32_t>(slot * 4));
}

// The type of `sprite` has the sprite's size while this lives.
class UseSize {
  public:
    explicit UseSize(uintptr_t sprite) : type_(field<uintptr_t>(sprite, kSpriteType)) {
        const auto* table =
            reinterpret_cast<const SizedVtable*>(field<uintptr_t>(sprite, 0) - offsetof(SizedVtable, slots));
        width_ = std::exchange(field<int>(type_, kTypeWidth), table->size.width);
        height_ = std::exchange(field<int>(type_, kTypeHeight), table->size.height);
    }
    ~UseSize() {
        field<int>(type_, kTypeWidth) = width_;
        field<int>(type_, kTypeHeight) = height_;
    }
    UseSize(const UseSize&) = delete;
    UseSize& operator=(const UseSize&) = delete;
    uintptr_t type() const { return type_; }

  private:
    uintptr_t type_;
    int width_ = 0;
    int height_ = 0;
};

void __fastcall draw(uintptr_t sprite, void*, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e,
                     uint32_t f) {
    UseSize use(sprite);
    field<float>(use.type(), kTypeBuiltScale) = kNoScale;
    reinterpret_cast<DrawFn>(original(kDrawSlot))(sprite, nullptr, a, b, c, d, e, f);
    field<float>(use.type(), kTypeBuiltScale) = kNoScale;
}

float __fastcall pick(uintptr_t sprite, void*, uint32_t a, uint32_t b, uint32_t c, uint32_t d, uint32_t e,
                      uint32_t f, uint32_t g, uint32_t h) {
    UseSize use(sprite);
    return reinterpret_cast<PickFn>(original(kPickSlot))(sprite, nullptr, a, b, c, d, e, f, g, h);
}

void* __fastcall scaled_size(uintptr_t sprite, void*, void* out) {
    UseSize use(sprite);
    return reinterpret_cast<SizeFn>(original(kSizeSlot))(sprite, nullptr, out);
}

// Never freed: a mod has few sizes, and a sprite may live as long as the game.
const SizedVtable& vtable_for(PictureSize size) {
    static std::map<std::pair<int, int>, SizedVtable> tables;
    auto [it, added] = tables.try_emplace({size.width, size.height});
    SizedVtable& table = it->second;
    if (added) {
        std::memcpy(&table, reinterpret_cast<const void*>(hooks::exe_va(kSpriteVtable) - 4),
                    offsetof(SizedVtable, size));
        table.slots[kDrawSlot] = reinterpret_cast<uintptr_t>(&draw);
        table.slots[kPickSlot] = reinterpret_cast<uintptr_t>(&pick);
        table.slots[kSizeSlot] = reinterpret_cast<uintptr_t>(&scaled_size);
        table.size = size;
    }
    return table;
}

} // namespace

PictureSize picture_size(const unsigned char* header, size_t size) {
    if (size < kPictureHeaderBytes) {
        return {};
    }
    auto u16 = [&](size_t at) { return header[at] | header[at + 1] << 8; };
    if (std::memcmp(header, "DDS ", 4) == 0) {
        return {u16(16), u16(12)};
    }
    // .tga has no signature: the image types the game's pictures use, and a known depth.
    int type = header[2];
    int depth = header[16];
    bool tga = (type == 2 || type == 3 || type == 10 || type == 11) &&
               (depth == 8 || depth == 16 || depth == 24 || depth == 32);
    return tga ? PictureSize{u16(12), u16(14)} : PictureSize{};
}

PictureSize picture_file_size(const std::string& path) {
    HMODULE exe = GetModuleHandleW(nullptr);
    using OpenFn = void*(__cdecl*)(const char*);
    using ReadFn = long long(__cdecl*)(void*, void*, unsigned, unsigned);
    using CloseFn = int(__cdecl*)(void*);
    auto open = reinterpret_cast<OpenFn>(GetProcAddress(exe, "PHYSFS_openRead"));
    auto read = reinterpret_cast<ReadFn>(GetProcAddress(exe, "PHYSFS_read"));
    auto close = reinterpret_cast<CloseFn>(GetProcAddress(exe, "PHYSFS_close"));
    if (!open || !read || !close) {
        return {};
    }
    void* file = nullptr;
    size_t dot = path.rfind(".tga");
    if (dot != std::string::npos) {
        file = open((path.substr(0, dot) + ".dds").c_str());
    }
    if (!file) {
        file = open(path.c_str());
    }
    if (!file) {
        return {};
    }
    unsigned char header[kPictureHeaderBytes];
    long long got = read(file, header, 1, sizeof(header));
    close(file);
    return picture_size(header, got > 0 ? static_cast<size_t>(got) : 0);
}

PictureSize sprite_size(uintptr_t sprite) {
    if (!sprite || field<uintptr_t>(sprite, 0) != hooks::exe_va(kSpriteVtable)) {
        return {};
    }
    uintptr_t type = field<uintptr_t>(sprite, kSpriteType);
    if (!type || field<uintptr_t>(type, 0) != hooks::exe_va(kTypeVtable)) {
        return {};
    }
    return {field<int>(type, kTypeWidth), field<int>(type, kTypeHeight)};
}

bool set_sprite_size(uintptr_t sprite, PictureSize size) {
    if (size.width <= 0 || size.height <= 0 || sprite_size(sprite).width <= 0) {
        return false;
    }
    field<uintptr_t>(sprite, 0) = reinterpret_cast<uintptr_t>(vtable_for(size).slots);
    return true;
}

} // namespace tgl
