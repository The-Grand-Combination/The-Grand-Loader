#include "features/multiplayer/build_report.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "features/multiplayer/build_check.h"
#include "features/multiplayer/build_checksum.h"
#include "features/multiplayer/build_manifest.h"
#include "game/string.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04 (docs/re/systems/checksum.md, "The version message"). A joining client connects, sends
// message 0xD, and the host answers with message 0x15: eight bytes of type, then its CVersion as script text.
//
// Host, NetSession_Service (0x00A61780), case 0xD:
//   0x00A61C90  CALL enet_packet_create      cdecl (data, size, flags), copies the data
//   The call gets a longer copy: the same bytes and one comment line with our manifest (build_manifest.h).
//
// Client, NetSession_JoinCheckVersion (0x00A64130), which waits up to five seconds for the answer:
//   0x00A642AE, 0x00A650C9  CALL enet_host_service   cdecl (host, event, timeout)
//   Both go to a function that takes our line off the packet (its length is cut back), so the game parses
//   exactly the text it always got. The game compares the two CVersions and refuses a difference (session
//   state 0xE).
//
// Client, multiplayer menu (FUN_00765870), the branch of state 0xE only: it makes one "connection_log_text"
// item with the text BAD_VERSION and appends it to the list "info_list":
//   0x007663FB  MOV EDX,[EAX]; MOV EDX,[EDX+0x10]   EAX = the list, ESI = the menu
//   0x00766400  PUSH 1; PUSH ECX (item); MOV ECX,EAX; CALL EDX
//   EDX is set to add_with_report instead, which makes the same call and then appends one item per
//   difference, made as the menu makes its own (0x0076617A-0x00766301).
//
// The menu calls the version check itself, so all of it runs on one thread. Nothing here changes who is
// refused. A client without this code cannot match a host that sends the line: build_checksum is on there and
// its DLLs count.

namespace cp::features {

namespace {

constexpr uint32_t kSendCallRva = 0x661C90;
constexpr uint32_t kPacketCreateRva = 0x689EB0;
constexpr uint32_t kServiceCallRvas[] = {0x6642AE, 0x6650C9};
constexpr uint32_t kServiceRva = 0x689D00;
constexpr uint32_t kAddSiteRva = 0x3663FB;
constexpr unsigned char kAddSiteBytes[] = {0x8B, 0x10, 0x8B, 0x52, 0x10};
constexpr uint32_t kListItemCtorRva = 0x5B1DF0;   // fastcall (ECX, EDX, item, const std::string* window)
constexpr uint32_t kTextSpriteSetRva = 0x65ECC0;  // ESI = sprite, stdcall (const std::string*, bool)

constexpr uint32_t kEventReceive = 3;
constexpr uint32_t kMessageVersion = 0x15;
constexpr uint32_t kMessageHeader = 8;  // type as a 64-bit number
constexpr size_t kListItemSize = 0x28;
constexpr size_t kMaxLines = 12;
constexpr size_t kMaxLineLength = 90;

struct ENetPacket {
    uint32_t references;
    uint32_t flags;
    char* data;
    uint32_t length;
};
struct ENetEvent {
    uint32_t type;
    void* peer;
    uint32_t channel;
    uint32_t data;
    ENetPacket* packet;
};
static_assert(offsetof(ENetEvent, packet) == 0x10 && offsetof(ENetPacket, length) == 0xC);

using PacketCreateFn = ENetPacket*(__cdecl*)(const char* data, uint32_t size, uint32_t flags);
using ServiceFn = int(__cdecl*)(void* host, ENetEvent* event, uint32_t timeout);

PacketCreateFn g_packet_create = nullptr;
ServiceFn g_service = nullptr;
uintptr_t g_text_sprite_set = 0;
uintptr_t g_add_resume = 0;
uintptr_t g_menu = 0;  // the menu of the last refused join, set by the thunk

bool g_host_sent = false;  // the last version message carried a manifest
Manifest g_host;           // that manifest

// This machine's manifest as of now. Leaving a game for the main menu adds 1 to the game's checksum (0x005F8268),
// which no file or setting shows.
Manifest current_manifest() {
    Manifest manifest = build_manifest();
    if (int32_t drift = checksum_drift()) {
        add_entry(manifest, "restart", std::to_string(drift));
    }
    return manifest;
}

ENetPacket* __cdecl create_version_packet(const char* data, uint32_t size, uint32_t flags) {
    std::string message(data, size);
    message += encode_manifest(current_manifest());
    return g_packet_create(message.data(), static_cast<uint32_t>(message.size()), flags);
}

// Takes the host's manifest off a version message.
void read_version_message(ENetPacket& packet) {
    if (packet.length < kMessageHeader || *reinterpret_cast<const uint32_t*>(packet.data) != kMessageVersion) {
        return;
    }
    std::string_view text(packet.data + kMessageHeader, packet.length - kMessageHeader);
    size_t at = find_manifest(text);
    g_host_sent = at != std::string_view::npos;
    g_host = g_host_sent ? decode_manifest(text.substr(at)) : Manifest();
    if (g_host_sent) {
        packet.length = static_cast<uint32_t>(kMessageHeader + at);
    }
}

int __cdecl service(void* host, ENetEvent* event, uint32_t timeout) {
    int result = g_service(host, event, timeout);
    if (result > 0 && event->type == kEventReceive && event->packet) {
        read_version_message(*event->packet);
    }
    return result;
}

uintptr_t call_method(uintptr_t object, uint32_t slot) {
    return reinterpret_cast<uintptr_t(__thiscall*)(uintptr_t)>(game::read32(game::read32(object) + slot))(object);
}

void set_sprite_text(uintptr_t sprite, const game::GameString* text) {
    __asm {
        push esi
        mov esi, sprite
        push 0
        push text
        call dword ptr [g_text_sprite_set]
        pop esi
    }
}

using AddItemFn = void(__thiscall*)(uintptr_t list, uintptr_t item, int);
void add_item(uintptr_t list, uintptr_t item, int flag) {
    reinterpret_cast<AddItemFn>(game::read32(game::read32(list) + 0x10))(list, item, flag);
}

void add_line(uintptr_t list, const std::string& line) {
    uintptr_t app = game::read32(g_menu + 4);
    game::GameString window = game::view_of("connection_log_text");
    game::GameString box_name = game::view_of("text");
    game::GameString text(line);

    uintptr_t edx = call_method(app, 0x3C);
    uintptr_t ecx = call_method(app, 0x34);
    using CtorFn = uintptr_t(__fastcall*)(uintptr_t, uintptr_t, void*, const game::GameString*);
    uintptr_t item = reinterpret_cast<CtorFn>(hooks::exe_addr(kListItemCtorRva))(
        ecx, edx, game::allocate(kListItemSize), &window);

    uintptr_t element = game::read32(item + 0x20);
    using FindFn = uintptr_t(__thiscall*)(uintptr_t, const game::GameString*);
    uintptr_t box = reinterpret_cast<FindFn>(game::read32(game::read32(element) + 0x3C))(element, &box_name);
    using AssignFn = void(__thiscall*)(uintptr_t, const game::GameString*, uint32_t, uint32_t);
    reinterpret_cast<AssignFn>(hooks::exe_addr(game::kStringAssignRva))(box + 0xDC, &text, 0, UINT32_MAX);
    set_sprite_text(game::read32(box + 0xA0), &text);
    add_item(list, item, 1);
}

std::vector<std::string> report() {
    if (!g_host_sent) {
        return {"The host's Performance Patch is missing, older, or has build_checksum = 0"};
    }
    std::vector<std::string> lines = manifest_differences(g_host, current_manifest());
    if (lines.empty()) {
        return {"Same plugins and settings: the game files or the ticked mods differ"};
    }
    return lines;
}

// Stands in for the list's vt[0x10]: the game's item, then ours.
void __fastcall add_with_report(uintptr_t list, uintptr_t, uintptr_t item, int flag) {
    add_item(list, item, flag);
    std::vector<std::string> lines = report();
    logf("build_checksum: the host refused this machine, %u difference(s):", static_cast<unsigned>(lines.size()));
    for (const std::string& line : lines) {
        logf("build_checksum:   %s", line.c_str());
    }
    for (size_t i = 0; i < lines.size() && i < kMaxLines; i++) {
        const std::string& line = lines[i];
        add_line(list, line.size() > kMaxLineLength ? line.substr(0, kMaxLineLength) + "..." : line);
    }
    if (lines.size() > kMaxLines) {
        add_line(list, std::to_string(lines.size() - kMaxLines) + " more in the_grand_loader.log");
    }
}

__declspec(naked) void add_thunk() {
    __asm {
        mov g_menu, esi
        mov edx, offset add_with_report
        jmp dword ptr [g_add_resume]
    }
}

}  // namespace

void install_build_report() {
    uintptr_t send = hooks::exe_addr(kSendCallRva);
    uintptr_t add = hooks::exe_addr(kAddSiteRva);
    uintptr_t create = hooks::exe_addr(kPacketCreateRva);
    uintptr_t service_entry = hooks::exe_addr(kServiceRva);
    uint32_t refused = 0;
    if (hooks::call_target(send) != create) {
        refused = kSendCallRva;
    }
    for (uint32_t rva : kServiceCallRvas) {
        if (hooks::call_target(hooks::exe_addr(rva)) != service_entry) {
            refused = rva;
        }
    }
    if (!hooks::expect_bytes(add, kAddSiteBytes, sizeof(kAddSiteBytes))) {
        refused = kAddSiteRva;
    }
    if (refused) {
        log_off("build_checksum: site %08X not recognised, the differing options are not named",
                hooks::listing_va(refused));
        return;
    }
    g_packet_create = reinterpret_cast<PacketCreateFn>(create);
    g_service = reinterpret_cast<ServiceFn>(service_entry);
    g_text_sprite_set = hooks::exe_addr(kTextSpriteSetRva);
    g_add_resume = add + sizeof(kAddSiteBytes);
    bool ok = hooks::redirect_call(send, create, reinterpret_cast<uintptr_t>(&create_version_packet));
    for (uint32_t rva : kServiceCallRvas) {
        ok = hooks::redirect_call(hooks::exe_addr(rva), service_entry, reinterpret_cast<uintptr_t>(&service)) && ok;
    }
    ok = hooks::jump_hook(add, kAddSiteBytes, sizeof(kAddSiteBytes), reinterpret_cast<uintptr_t>(&add_thunk)) && ok;
    if (!ok) {
        log_off("build_checksum: a site could not be written, the differing options may not be named");
        return;
    }
    logf("build_checksum: a refused player is told which options and plugin files differ from the host's");
}

}  // namespace cp::features
