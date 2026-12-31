// fix_ai_brigade_size, run on a made-up image: the bytes of its sites (docs/re/symbols/patch_sites.csv) at
// their addresses, armies in our own memory, and each hooked instruction executed with known registers.
#include <windows.h>

#include <cstdint>
#include <cstring>

#include "features/stability/brigade_size.h"
#include "hooks/memory.h"
#include "test.h"

namespace {

using cp::features::brigades_within;
using cp::features::thousands_of_men;

constexpr size_t kImageSize = 0x1092000;

struct Registers {
    uint32_t eax, ebx, ecx, edx, esi, edi, ebp;
    uint32_t pad;
    double xmm0, xmm1;
    uint32_t stack_moved;
};

Registers* g_registers;
uintptr_t g_entry;
uint32_t g_stack;
uint32_t g_eax;

// clang-format off

__declspec(naked) void capture() {
    __asm {
        mov g_eax, eax
        mov eax, g_registers
        mov [eax + 4], ebx
        mov [eax + 8], ecx
        mov [eax + 12], edx
        mov [eax + 16], esi
        mov [eax + 20], edi
        mov [eax + 24], ebp
        movsd qword ptr [eax + 32], xmm0
        movsd qword ptr [eax + 40], xmm1
        mov ecx, g_eax
        mov [eax], ecx
        mov ecx, esp
        sub ecx, g_stack
        mov [eax + 48], ecx
        mov esp, g_stack
        pop edi
        pop esi
        pop ebx
        pop ebp
        ret
    }
}

__declspec(naked) void __cdecl enter_code() {
    __asm {
        push ebp
        push ebx
        push esi
        push edi
        mov g_stack, esp
        mov eax, g_registers
        movsd xmm0, qword ptr [eax + 32]
        movsd xmm1, qword ptr [eax + 40]
        mov ebx, [eax + 4]
        mov ecx, [eax + 8]
        mov edx, [eax + 12]
        mov esi, [eax + 16]
        mov edi, [eax + 20]
        mov ebp, [eax + 24]
        mov eax, [eax]
        jmp dword ptr [g_entry]
    }
}

// clang-format on

unsigned char* g_image = nullptr;

void put(uint32_t rva, std::initializer_list<int> bytes) {
    for (int b : bytes) {
        g_image[rva++] = static_cast<unsigned char>(b);
    }
}

void put_call(uint32_t rva, uint32_t target) {
    g_image[rva] = 0xE8;
    *reinterpret_cast<uint32_t*>(g_image + rva + 1) = target - (rva + 5);
}

// Runs the image's code from `entry` until it reaches `end`.
void run(uint32_t entry, uint32_t end, Registers& registers) {
    static uintptr_t capture_at = reinterpret_cast<uintptr_t>(&capture);
    unsigned char kept[6];
    std::memcpy(kept, g_image + end, sizeof(kept));
    put(end, {0xFF, 0x25}); // JMP [capture_at]
    *reinterpret_cast<uint32_t*>(g_image + end + 2) = reinterpret_cast<uint32_t>(&capture_at);
    FlushInstructionCache(GetCurrentProcess(), g_image + end, sizeof(kept));
    g_registers = &registers;
    g_entry = reinterpret_cast<uintptr_t>(g_image) + entry;
    enter_code();
    std::memcpy(g_image + end, kept, sizeof(kept));
}

bool __fastcall yes(void*) {
    return true;
}
bool __fastcall no(void*) {
    return false;
}

// An army of `count` brigades of one type, a CAIArmy that commands it, and a CAIKing whose country has it.
struct World {
    uint32_t definition[0x100 / 4]{};
    uint32_t brigade[0x100 / 4]{};
    uint32_t nodes[64][3]{};
    uint32_t army[0x200 / 4]{};
    uint32_t fleet[0x200 / 4]{};
    uint32_t army_vtable[16]{};
    uint32_t fleet_vtable[16]{};
    uint32_t army_node[3]{};
    uint32_t fleet_node[3]{};
    uint32_t ai_army[0x100 / 4]{};
    uint32_t king[0x40 / 4]{};
    uint32_t country[0x800 / 4]{};
    uint32_t countries[2]{};
    uint32_t manager[2]{};
    uint32_t frame[64]{};

    static uint32_t at(const void* p) { return reinterpret_cast<uint32_t>(p); }
    uint32_t ebp() { return at(&frame[32]); }
    uint32_t& local(int offset) { return frame[32 + offset / 4]; }

    World(int count, uint32_t men) {
        definition[0xB0 / 4] = men;
        brigade[0x38 / 4] = at(definition);
        for (int i = 0; i < count; ++i) {
            nodes[i][0] = at(brigade);
            nodes[i][2] = i + 1 < count ? at(nodes[i + 1]) : 0;
        }
        army_vtable[0x38 / 4] = at(&yes);
        fleet_vtable[0x38 / 4] = at(&no);
        army[0] = at(army_vtable);
        army[0x90 / 4] = count ? at(nodes) : 0;
        army[0x98 / 4] = count;
        fleet[0] = at(fleet_vtable);
        fleet[0x90 / 4] = 1; // not a list: reading it would crash
        fleet_node[0] = at(fleet);
        fleet_node[2] = at(army_node);
        army_node[0] = at(army);
        ai_army[0xAC / 4] = at(army_node);
        country[0x7B4 / 4] = at(fleet_node);
        countries[1] = at(country);
        manager[0] = 2;
        manager[1] = at(countries);
        king[0x38 / 4] = 1;
        *reinterpret_cast<uint32_t*>(g_image + 0xE587E4) = at(manager);
    }

    Registers registers() { return {0x11, 0x22, 0x33, 0x44, 0x55, 0x66, ebp(), 0, 1.5, 2.5, 0}; }
};

void build_image() {
    g_image = static_cast<unsigned char*>(
        VirtualAlloc(nullptr, kImageSize, MEM_RESERVE | MEM_COMMIT, PAGE_EXECUTE_READWRITE));
    put(0x44E3BB, {0xF2, 0x0F, 0x59, 0x0D});
    *reinterpret_cast<uint32_t*>(g_image + 0x44E3BF) = reinterpret_cast<uint32_t>(g_image) + 0xA45620;
    put(0x42C9CB, {0x69, 0xFF, 0xB8, 0x0B, 0, 0});
    put(0x42CDD2, {0x69, 0xC9, 0xB8, 0x0B, 0, 0});
    put(0x42D012, {0x69, 0xC9, 0xB8, 0x0B, 0, 0});
    put(0x42CE0E, {0x8D, 0x14, 0x7F, 0xF3, 0x0F, 0x2A, 0xC2});
    put(0x42D04E, {0x8D, 0x14, 0x7F, 0xF3, 0x0F, 0x2A, 0xC2});
    put(0x42B844, {0x8D, 0x0C, 0x40, 0xB8, 0xD3, 0x4D, 0x62, 0x10});
    put(0x42BBBC, {0x8D, 0x0C, 0x40, 0xB8, 0xD3, 0x4D, 0x62, 0x10});
    put(0x44EAA7, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xEE});
    put(0x44EEFE, {0xB8, 0x55, 0x55, 0x55, 0x55, 0xF7, 0xE9});
    put(0x4521E5, {0x8D, 0x3C, 0x76, 0x8B, 0x34, 0x9A});
    put(0x452800, {0x8D, 0x0C, 0x49, 0x2B, 0xC8});
    put(0x45290F, {0x8D, 0x04, 0x49, 0x2B, 0xF8});
    put(0x452914, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xEF});
    for (uint32_t rva : {0x45201Au, 0x452273u, 0x452809u}) {
        put(rva, {0xB8, 0x56, 0x55, 0x55, 0x55, 0xF7, 0xE9});
    }
    put(0x44B51A, {0x56}); // PUSH ESI / CALL
    put_call(0x44B51B, 0x451BD0);
    put(0x451BD0, {0xC2, 0x04, 0x00});
    put(0x45149A, {0x50, 0x50, 0x57}); // three arguments / CALL
    put_call(0x45149D, 0x44E9F0);
    put(0x44E9F0, {0xC2, 0x0C, 0x00});
}

// Everything but the listed result must be as it was.
#define CHECK_UNCHANGED(now, was, field) CHECK((now).field == (was).field)

void check_sites(int count, int men) {
    World world(count, men);
    const Registers was = world.registers();
    const uint32_t army = World::at(world.army);

    Registers r = was; // the men an army needs to be sent to a hostile region
    r.ebx = army;
    r.xmm1 = count * 0.75;
    run(0x44E3BB, 0x44E3C3, r);
    CHECK(r.xmm1 == count * 0.75 * (men / 1000.0));
    CHECK_UNCHANGED(r, was, eax);
    CHECK_UNCHANGED(r, was, esi);
    CHECK_UNCHANGED(r, was, xmm0);
    CHECK(r.stack_moved == 0);

    r = was;
    world.local(-8) = army;
    r.edi = count;
    run(0x42C9CB, 0x42C9D1, r);
    CHECK(r.edi == uint32_t(count * men));
    CHECK_UNCHANGED(r, was, eax);

    world.local(0x0C) = army;
    for (uint32_t site : {0x42CDD2u, 0x42D012u}) {
        r = was;
        r.ecx = 7;
        run(site, site + 6, r);
        CHECK(r.ecx == uint32_t(7 * men));
        CHECK_UNCHANGED(r, was, eax);
        CHECK_UNCHANGED(r, was, edi);
        CHECK_UNCHANGED(r, was, xmm1);
    }
    for (uint32_t site : {0x42CE0Eu, 0x42D04Eu}) {
        r = was;
        r.edi = 7;
        run(site, site + 7, r);
        float thousands;
        std::memcpy(&thousands, &r.xmm0, sizeof(thousands));
        CHECK(thousands == float(7 * men / 1000));
        CHECK(r.edi == 7);
        CHECK_UNCHANGED(r, was, xmm1);
    }
    world.local(8) = World::at(world.ai_army);
    for (uint32_t site : {0x42B844u, 0x42BBBCu}) {
        r = was;
        r.eax = 7;
        run(site, site + 8, r);
        CHECK(r.ecx == uint32_t(7 * men / 1000));
        CHECK(r.eax == 0x10624DD3);
        CHECK_UNCHANGED(r, was, esi);
        CHECK_UNCHANGED(r, was, ebx);
    }

    // The country's average, taken at either call; the call itself still arrives and cleans its stack.
    World other(1, 9000);
    r = other.registers();
    r.esi = World::at(other.king);
    run(0x44B51A, 0x44B520, r);
    *reinterpret_cast<uint32_t*>(g_image + 0xE587E4) = World::at(world.manager);
    r = was;
    r.edi = World::at(world.king);
    run(0x45149A, 0x4514A2, r);
    CHECK(r.stack_moved == 0);
    CHECK_UNCHANGED(r, was, ecx);

    r = was;
    world.local(0x10) = 50;
    r.esi = 20;
    run(0x44EAA7, 0x44EABA, r);
    CHECK(int(r.eax) == 50 - 20 * 1000 / men);

    r = was;
    world.local(-0x24) = 90;
    r.ecx = 20;
    run(0x44EEFE, 0x44EF19, r);
    CHECK(int(r.eax) == 90 - 20 * 1000 / men * 3);
    CHECK_UNCHANGED(r, was, ebx);
    CHECK_UNCHANGED(r, was, edi);

    r = was;
    r.ecx = 20;
    run(0x45201A, 0x452028, r);
    CHECK(int(r.eax) == 20 * 1000 / men);
    CHECK_UNCHANGED(r, was, edi);
    CHECK_UNCHANGED(r, was, esi);

    const uint32_t provinces[] = {1, 2, 3, 4};
    r = was;
    r.edx = World::at(provinces);
    r.ebx = 2;
    r.esi = 7;
    run(0x4521E5, 0x4521EB, r);
    CHECK(int(r.edi) == 7 * men / 1000);
    CHECK(r.esi == 3);
    CHECK(r.edx == World::at(provinces));

    r = was;
    r.ecx = 20;
    run(0x452273, 0x452281, r);
    CHECK(int(r.edi) == 20 * 1000 / men);
    CHECK_UNCHANGED(r, was, esi);

    r = was;
    r.ecx = 7;
    r.eax = 5;
    run(0x452800, 0x452805, r);
    CHECK(int(r.ecx) == 7 * men / 1000 - 5);
    CHECK_UNCHANGED(r, was, esi);

    r = was;
    r.ecx = 20;
    run(0x452809, 0x452817, r);
    CHECK(int(r.ebx) == 20 * 1000 / men);
    CHECK_UNCHANGED(r, was, esi);

    r = was;
    r.ecx = 7;
    r.edi = 40;
    run(0x45290F, 0x452914, r);
    CHECK(int(r.edi) == 40 - 7 * men / 1000);
    CHECK_UNCHANGED(r, was, ebx);

    r = was;
    r.edi = 20;
    run(0x452914, 0x452922, r);
    CHECK(int(r.eax) == 20 * 1000 / men);
    CHECK(r.edi == 20);
    CHECK_UNCHANGED(r, was, ebx);
    CHECK(r.stack_moved == 0);
}

} // namespace

TEST(ai_brigade_size_with_vanilla_brigades_is_vanilla) {
    for (int n = -200; n <= 5000; ++n) {
        CHECK(thousands_of_men(n, 3000) == n * 3);
        CHECK(brigades_within(n, 3000) == n / 3);
    }
}

TEST(ai_brigade_size_sites) {
    const uintptr_t base = tgl::hooks::exe_base();
    build_image();
    tgl::hooks::set_exe_base(g_image);
    cp::Config config;
    config.fix_ai_brigade_size = true;
    cp::features::install_ai_brigade_size(config);
    CHECK(g_image[0x452914] == 0xE9);
    for (int men : {3000, 1000, 2000, 1500, 500}) {
        check_sites(10, men);
    }
    tgl::hooks::set_exe_base(reinterpret_cast<const void*>(base));
    VirtualFree(g_image, 0, MEM_RELEASE);
}

TEST(ai_brigade_size_refuses_another_exe) {
    const uintptr_t base = tgl::hooks::exe_base();
    build_image();
    g_image[0x452914] = 0x90;
    tgl::hooks::set_exe_base(g_image);
    cp::Config config;
    config.fix_ai_brigade_size = true;
    cp::features::install_ai_brigade_size(config);
    CHECK(g_image[0x44E3BB] == 0xF2);
    CHECK(g_image[0x44B51B] == 0xE8 &&
          *reinterpret_cast<uint32_t*>(g_image + 0x44B51C) == 0x451BD0 - 0x44B520);
    tgl::hooks::set_exe_base(reinterpret_cast<const void*>(base));
    VirtualFree(g_image, 0, MEM_RELEASE);
}
