#pragma once

// Random goods pools, and calls of the pool loops with the register conventions of the game's functions.

#include <cstddef>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <random>

namespace goods {

// The layout of the game's CGoodsPool, with its own room for the values so that nothing is allocated.
struct Pool {
    uint32_t header[2];
    uint8_t slots[64];
    int64_t* begin;
    int64_t* end;
    int64_t* capacity;
    int64_t values[72];
};
static_assert(offsetof(Pool, slots) == 0x08 && offsetof(Pool, begin) == 0x48);

inline void copy(Pool& to, const Pool& from) {
    to = from;
    to.begin = to.values;
    to.end = to.values + (from.end - from.begin);
    to.capacity = to.values + 72;
}

inline bool same(const Pool& a, const Pool& b) {
    return std::memcmp(a.slots, b.slots, sizeof(a.slots)) == 0 && a.end - a.begin == b.end - b.begin &&
           std::memcmp(a.values, b.values, sizeof(a.values)) == 0;
}

// Values of every size, negative ones included. Slots past `count` hold garbage, as in a pool the game
// copied.
inline int64_t random_value(std::mt19937& rng) {
    uint64_t bits = (uint64_t{rng()} << 32) | rng();
    return static_cast<int64_t>(bits) >> (rng() % 64);
}

inline void fill(Pool& pool, std::mt19937& rng, int count) {
    std::memset(&pool, 0, sizeof(pool));
    pool.begin = pool.values;
    pool.end = pool.values + 1;
    pool.capacity = pool.values + 72;
    unsigned density = rng() % 9;
    for (int good = 0; good < 64; good++) {
        if (good >= count) {
            pool.slots[good] = static_cast<uint8_t>(rng());
        } else if (rng() % 8 < density) {
            pool.slots[good] = static_cast<uint8_t>(pool.end - pool.begin);
            *pool.end++ = random_value(rng);
        }
    }
}

// The registers a loop starts with and leaves behind.
struct Registers {
    uint32_t eax, ebx, esi, edi;
    uint32_t xmm[8];     // XMM0 and XMM1
    uint32_t stack_left; // out: bytes of arguments the function did not clean
};

// Calls `function` with these registers and `count` stack arguments, stack[0] nearest the return address.
__declspec(naked) inline void __cdecl invoke(Registers* /*registers*/, void* /*function*/, int /*count*/,
                                             const uint32_t* /*stack*/) {
    // clang-format off
    __asm {
        push ebp
        mov ebp, esp
        push ebx
        push esi
        push edi
        mov ecx, [ebp + 10h]
        mov edx, [ebp + 14h]
    argument:
        test ecx, ecx
        jz ready
        dec ecx
        push dword ptr [edx + ecx * 4]
        jmp argument
    ready:
        mov edx, [ebp + 8]
        movdqu xmm0, [edx + 10h]
        movdqu xmm1, [edx + 20h]
        mov eax, [edx]
        mov ebx, [edx + 4]
        mov esi, [edx + 8]
        mov edi, [edx + 0Ch]
        call dword ptr [ebp + 0Ch]
        mov edx, [ebp + 8]
        mov [edx], eax
        mov [edx + 4], ebx
        mov [edx + 8], esi
        mov [edx + 0Ch], edi
        movdqu [edx + 10h], xmm0
        movdqu [edx + 20h], xmm1
        lea ecx, [ebp - 0Ch]
        sub ecx, esp
        mov [edx + 30h], ecx
        lea esp, [ebp - 0Ch]
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
    // clang-format on
}

inline uint32_t address(const void* p) {
    return reinterpret_cast<uint32_t>(p);
}

// `kept`: EBX, ESI, EDI, XMM0 and XMM1 came back unchanged and the arguments were cleaned.
struct Result {
    uint32_t eax;
    bool kept;
};

inline Result call(void* function, uint32_t eax, uint32_t esi, std::initializer_list<uint32_t> stack) {
    Registers before{eax, 0x11223344, esi, 0x55667788, {1, 2, 3, 4, 5, 6, 7, 8}, 0};
    Registers after = before;
    invoke(&after, function, static_cast<int>(stack.size()), stack.begin());
    before.eax = after.eax;
    return {after.eax, std::memcmp(&before, &after, sizeof(before)) == 0};
}

} // namespace goods
