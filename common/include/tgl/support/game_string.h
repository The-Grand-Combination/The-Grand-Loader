#pragma once

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <string>
#include <type_traits>

namespace tgl {

// MSVC 2010 std::string as the game lays it out: 16-byte inline buffer or heap pointer, size, capacity
// (inline while below 16), then the empty allocator padded to four bytes. 0x1C bytes. One made here is a view
// for the game to read (copy from), never for it to destroy.
struct GameString {
    static constexpr uint32_t kInlineCapacity = 15;

    union {
        char buf[16];
        const char* ptr;
    };
    uint32_t size;
    uint32_t capacity;
    uint32_t allocator;

    GameString() : buf{}, size(0), capacity(kInlineCapacity), allocator(0) {}

    // Short text inline, longer text by pointer to `text`, which must outlive every use of this object.
    GameString(const char* text, size_t length)
        : buf{}, size(static_cast<uint32_t>(length)), capacity(kInlineCapacity), allocator(0) {
        if (length <= kInlineCapacity) {
            std::memcpy(buf, text, length);
        } else {
            ptr = text;
            capacity = size;
        }
    }
    explicit GameString(const std::string& s) : GameString(s.c_str(), s.size()) {}

    const char* c_str() const { return capacity > kInlineCapacity ? ptr : buf; }

    // A copy of the game's string at `at`, at most `max` characters of it.
    static std::string copy(uintptr_t at, size_t max = SIZE_MAX) {
        const auto* s = reinterpret_cast<const GameString*>(at);
        return std::string(s->c_str(), s->size < max ? s->size : max);
    }
};
static_assert(sizeof(GameString) == 0x1C, "VS2010 std::string is 28 bytes");
static_assert(offsetof(GameString, size) == 0x10 && offsetof(GameString, capacity) == 0x14,
              "fields where the game reads them");
static_assert(std::is_trivially_copyable_v<GameString>, "passed to the game by value");

} // namespace tgl
