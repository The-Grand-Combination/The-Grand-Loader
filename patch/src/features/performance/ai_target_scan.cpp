// fast_ai_target_scan: the AI's daily target scan asks "at war?" without reading every relation.
//
// AI_TargetScan (0x0084B0F0, thiscall, once per AI country per day) loops over every tag, provinces or not. For
// each one other than itself it starts with
//
//   0x0084B290  MOV EDX,[EBX+0xBE8]        EBX = the AI's country, EDI = the other's index
//   0x0084B296  MOV EDX,[EDX+EDI*4]        the relation object of the pair
//   0x0084B299  CMP dword [EDX+0x34],0     its war
//   0x0084B29D  JNE 0x0084B303
//
// and waits on RAM for each object: most of the function's own time. The three instructions become
//
//   0x0084B290  CMP byte [EDI+g_at_war],0  and NOPs
//
// with the same flag for the JNE. EDX is dead there: 0x0084B2A4, 0x0084B2D5 and, after the JNE, 0x0084B316 set it
// again, and Vector_PushBack8 (0x004D61D0, called at 0x0084B30A) takes EAX and EDI only.
//
// g_at_war has one byte per country index and is filled right before the loop, at 0x0084B25B (MOV EAX,1 /
// MOV [ESP+0x10],EAX; EBX is the country already), from the country's list of enemies (enemy_list.h). Nothing in
// the loop declares or ends a war: it only fills the AI's own vector at +0x70. The array cannot be too small:
// there is a relation object per pair of countries, and 65536 countries of them do not fit in memory.

#include "features/performance/ai_target_scan.h"

#include <cstdint>
#include <cstring>

#include "features/performance/enemy_list.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

namespace cp::features {

namespace {

constexpr uint32_t kLoopStartRva = 0x0044B25B;
constexpr unsigned char kLoopStartBytes[] = {0xB8, 0x01, 0x00, 0x00, 0x00, 0x89, 0x44, 0x24, 0x10};
constexpr uint32_t kTestRva = 0x0044B290;
constexpr unsigned char kTestBytes[] = {0x8B, 0x93, 0xE8, 0x0B, 0x00, 0x00, 0x8B,
                                        0x14, 0xBA, 0x83, 0x7A, 0x34, 0x00};

constexpr uint32_t kMaxCountries = 65536;
unsigned char g_at_war[kMaxCountries];
uint32_t g_marked = 0; // bytes of g_at_war that may be set

uintptr_t g_loop_start = 0;
bool g_active = false;

void __stdcall mark_enemies(uintptr_t country) {
    std::memset(g_at_war, 0, g_marked);
    g_marked = static_cast<uint32_t>(game::country_count());
    if (enemy_lists_agree()) {
        for_each_enemy(country, [](uint32_t index) {
            if (index < g_marked) {
                g_at_war[index] = 1;
            }
        });
        return;
    }
    for (uint32_t i = 1; i < g_marked; i++) {
        g_at_war[i] = at_war_by_relation(country, i);
    }
}

__declspec(naked) void loop_start_thunk() {
    CP_SAVE_ALL
    __asm {
        push ebx                    ; the AI's country
        call mark_enemies
    }
    CP_RESTORE_ALL
    __asm jmp dword ptr [g_loop_start]
}

} // namespace

bool ai_target_scan_active() { return g_active; }

void install_ai_target_scan(const Config& config) {
    if (!config.fast_ai_target_scan) {
        logf("fast_ai_target_scan: disabled");
        return;
    }
    const uintptr_t start = hooks::exe_addr(kLoopStartRva), test = hooks::exe_addr(kTestRva);
    if (!hooks::expect_bytes(start, kLoopStartBytes, sizeof kLoopStartBytes) ||
        !hooks::expect_bytes(test, kTestBytes, sizeof kTestBytes)) {
        log_off("fast_ai_target_scan: site %08X or %08X not recognised, off", hooks::listing_va(kLoopStartRva),
                hooks::listing_va(kTestRva));
        return;
    }
    // The marks first: without them the new test would be wrong, while they alone change nothing.
    g_loop_start = hooks::make_trampoline(start, sizeof kLoopStartBytes);
    if (!g_loop_start || !hooks::jump_hook(start, kLoopStartBytes, sizeof kLoopStartBytes,
                                           reinterpret_cast<uintptr_t>(&loop_start_thunk))) {
        log_off("fast_ai_target_scan: could not hook %08X, off", hooks::listing_va(kLoopStartRva));
        return;
    }
    unsigned char code[sizeof kTestBytes];
    std::memset(code, 0x90, sizeof code);
    code[0] = 0x80; // CMP byte ptr [EDI + disp32], imm8
    code[1] = 0xBF;
    const uint32_t marks = static_cast<uint32_t>(reinterpret_cast<uintptr_t>(g_at_war));
    std::memcpy(code + 2, &marks, sizeof marks);
    code[6] = 0;
    if (!hooks::write_bytes(test, code, sizeof code)) {
        log_off("fast_ai_target_scan: could not write %08X, off", hooks::listing_va(kTestRva));
        return;
    }
    g_active = true;
    logf("fast_ai_target_scan: active, wars are read from the AI country's list of enemies");
}

} // namespace cp::features
