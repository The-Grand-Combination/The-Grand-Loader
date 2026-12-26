// The loops of `fast_goods_pools`; what they replace and why the results are the same is in goods_pools.cpp.
//
// Written in assembly because the callers were compiled with LTCG: they may know which registers an
// original leaves alone. Each loop changes EAX, ECX, EDX and the flags only, as the originals do; the two
// XMM registers it uses are put back.
//
// Frame, the same in all five (EBP-based):
//   [ebp-10h] saved XMM0    [ebp-20h] saved XMM1
//   [ebp-24h] MASK, the goods of the current block still to visit
//   [ebp-28h] GOOD, the good being visited
//   [ebp-30h] TEMP, 8 bytes
// EBX = first good of the block, EDI = the pool whose goods are visited, ESI = the other pool or the result.

#include "features/performance/goods_pool_loops.h"

namespace cp::features {

const int* g_goods_count = nullptr;
uintptr_t g_goods_push_back = 0;

// CGoodsPool: +0x08 one byte per good, its slot in the values (0 = not in the pool); +0x48 vector<int64>.
#define SLOTS 08h
#define VALUES 48h
#define VALUES_END 4Ch

#define MASK dword ptr[ebp - 24h]
#define GOOD dword ptr[ebp - 28h]
#define TEMP ebp - 30h

// clang-format off
#define POOL_LOOP_ENTER                 \
    __asm push ebp                      \
    __asm mov ebp, esp                  \
    __asm sub esp, 30h                  \
    __asm movdqu [ebp - 10h], xmm0      \
    __asm movdqu [ebp - 20h], xmm1      \
    __asm push ebx                      \
    __asm push esi                      \
    __asm push edi

#define POOL_LOOP_LEAVE                 \
    __asm pop edi                       \
    __asm pop esi                       \
    __asm pop ebx                       \
    __asm movdqu xmm0, [ebp - 10h]      \
    __asm movdqu xmm1, [ebp - 20h]      \
    __asm mov esp, ebp                  \
    __asm pop ebp

// Goes to `visit` with ECX = GOOD = the next good with a slot in EDI, in ascending order; falls through
// after the last. The body jumps back to `next`. Bytes past g_goodsCount are ignored: the game's pool copy
// does not initialise them. Blocks of 16 stay inside the 64 bytes of slots.
#define POOL_LOOP_WALK                  \
    __asm xor ebx, ebx                  \
    __asm jmp first                     \
    __asm next:                         \
    __asm mov edx, MASK                 \
    __asm pick:                         \
    __asm test edx, edx                 \
    __asm jz block_done                 \
    __asm bsf ecx, edx                  \
    __asm lea eax, [edx - 1]            \
    __asm and edx, eax                  \
    __asm mov MASK, edx                 \
    __asm add ecx, ebx                  \
    __asm mov GOOD, ecx                 \
    __asm jmp visit                     \
    __asm block_done:                   \
    __asm add ebx, 16                   \
    __asm first:                        \
    __asm mov ecx, g_goods_count        \
    __asm mov ecx, [ecx]                \
    __asm sub ecx, ebx                  \
    __asm jle done                      \
    __asm movdqu xmm0, [edi + ebx + SLOTS] \
    __asm pxor xmm1, xmm1               \
    __asm pcmpeqb xmm0, xmm1            \
    __asm pmovmskb edx, xmm0            \
    __asm xor edx, 0FFFFh               \
    __asm cmp ecx, 16                   \
    __asm jge pick                      \
    __asm mov eax, 1                    \
    __asm shl eax, cl                   \
    __asm dec eax                       \
    __asm and edx, eax                  \
    __asm jmp pick                      \
    __asm done:

// The good is not in the pool ESI yet: its slot is the current end of the values, where the value EAX
// points to is appended. The game's push_back keeps EBX and ESI; EDI is ours to keep.
#define POOL_APPEND                     \
    __asm mov ecx, GOOD                 \
    __asm mov edx, [esi + VALUES_END]   \
    __asm sub edx, [esi + VALUES]       \
    __asm sar edx, 3                    \
    __asm mov [esi + ecx + SLOTS], dl   \
    __asm push edi                      \
    __asm lea edi, [esi + VALUES]       \
    __asm call g_goods_push_back        \
    __asm pop edi

__declspec(naked) void goods_subtract() {
    POOL_LOOP_ENTER
    __asm {
        mov edi, [ebp + 8]
    }
    POOL_LOOP_WALK
    POOL_LOOP_LEAVE
    __asm {
        mov eax, esi
        ret 4
    visit:
        movzx eax, byte ptr [edi + ecx + SLOTS]
        mov edx, [edi + VALUES]
        lea edx, [edx + eax * 8]
        movzx eax, byte ptr [esi + ecx + SLOTS]
        test eax, eax
        jz append
        mov ecx, [esi + VALUES]
        lea ecx, [ecx + eax * 8]
        mov eax, [edx]
        mov edx, [edx + 4]
        sub [ecx], eax
        sbb [ecx + 4], edx
        jmp next
    append:
        xor eax, eax
        xor ecx, ecx
        sub eax, [edx]
        sbb ecx, [edx + 4]
        mov [TEMP], eax
        mov [TEMP + 4], ecx
        lea eax, [TEMP]
    }
    POOL_APPEND
    __asm {
        jmp next
    }
}

__declspec(naked) void goods_add() {
    POOL_LOOP_ENTER
    __asm {
        mov edi, [ebp + 8]
    }
    POOL_LOOP_WALK
    POOL_LOOP_LEAVE
    __asm {
        mov eax, esi
        ret 4
    visit:
        movzx eax, byte ptr [edi + ecx + SLOTS]
        mov edx, [edi + VALUES]
        lea edx, [edx + eax * 8]
        movzx eax, byte ptr [esi + ecx + SLOTS]
        test eax, eax
        jz append
        mov ecx, [esi + VALUES]
        lea ecx, [ecx + eax * 8]
        mov eax, [edx]
        mov edx, [edx + 4]
        add [ecx], eax
        adc [ecx + 4], edx
        jmp next
    append:
        mov eax, edx
    }
    POOL_APPEND
    __asm {
        jmp next
    }
}

__declspec(naked) void goods_add_scaled() {
    POOL_LOOP_ENTER
    __asm {
        mov esi, [ebp + 8]
        mov edi, [ebp + 0Ch]
    }
    POOL_LOOP_WALK
    POOL_LOOP_LEAVE
    __asm {
        ret 10h
    visit:
        movzx eax, byte ptr [edi + ecx + SLOTS]
        mov edx, [edi + VALUES]
        lea edx, [edx + eax * 8]
        // EDX:EAX = the low 64 bits of value * factor (what __allmul returns), then >> 15 with the sign
        mov eax, [edx + 4]
        imul eax, [ebp + 10h]
        mov ecx, [edx]
        imul ecx, [ebp + 14h]
        add ecx, eax
        mov eax, [edx]
        mul dword ptr [ebp + 10h]
        add edx, ecx
        shrd eax, edx, 15
        sar edx, 15
        mov [TEMP], eax
        mov ecx, GOOD
        movzx ecx, byte ptr [esi + ecx + SLOTS]
        test ecx, ecx
        jz append
        mov eax, [esi + VALUES]
        lea ecx, [eax + ecx * 8]
        mov eax, [TEMP]
        add [ecx], eax
        adc [ecx + 4], edx
        jmp next
    append:
        mov [TEMP + 4], edx
        lea eax, [TEMP]
    }
    POOL_APPEND
    __asm {
        jmp next
    }
}

__declspec(naked) void goods_dot() {
    POOL_LOOP_ENTER
    __asm {
        mov edi, [ebp + 8]
        mov dword ptr [esi], 0
        mov dword ptr [esi + 4], 0
    }
    POOL_LOOP_WALK
    POOL_LOOP_LEAVE
    __asm {
        mov eax, esi
        ret 8
    visit:
        movzx eax, byte ptr [edi + ecx + SLOTS]
        mov edx, [edi + VALUES]
        lea edx, [edx + eax * 8]
        mov eax, [ebp + 0Ch]
        movzx ecx, byte ptr [eax + ecx + SLOTS]  // 0 when b lacks the good: slot 0 of the values, as the game
        mov eax, [eax + VALUES]
        lea ecx, [eax + ecx * 8]
        mov eax, [edx + 4]
        imul eax, [ecx]
        mov [TEMP], eax
        mov eax, [ecx + 4]
        imul eax, [edx]
        add [TEMP], eax
        mov eax, [edx]
        mul dword ptr [ecx]
        add edx, [TEMP]
        shrd eax, edx, 15
        sar edx, 15
        add [esi], eax
        adc [esi + 4], edx
        jmp next
    }
}

__declspec(naked) void goods_clamp() {
    POOL_LOOP_ENTER
    __asm {
        mov esi, eax
        mov edi, [ebp + 8]
        mov dword ptr [TEMP], 0
    }
    POOL_LOOP_WALK
    __asm {
        mov eax, [TEMP]
    }
    POOL_LOOP_LEAVE
    __asm {
        ret 4
    visit:
        movzx eax, byte ptr [edi + ecx + SLOTS]
        mov edx, [edi + VALUES]
        lea edx, [edx + eax * 8]
        movzx ecx, byte ptr [esi + ecx + SLOTS]
        mov eax, [esi + VALUES]
        lea ecx, [eax + ecx * 8]
        mov eax, [ecx + 4]
        cmp eax, [edx + 4]
        jg next
        jl take
        mov eax, [ecx]
        cmp eax, [edx]
        jae next
    take:
        mov eax, [ecx]
        mov ecx, [ecx + 4]
        mov [edx], eax
        mov [edx + 4], ecx
        mov dword ptr [TEMP], 1
        jmp next
    }
}
// clang-format on

} // namespace cp::features
