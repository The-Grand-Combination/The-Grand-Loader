#include "features/interface/mod_message_settings.h"

#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

#include "tgl/support/physfs.h"

#include "features/interface/mod_message_settings/version.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// v2game.exe 3.04, App_LoadGameData (0x00639120): MessageTypes_Read reads interface/messagetypes.txt
// (0x0063C4AA), the mod's when it has one. Then
//
//   0x0063C53E  PUSH "messagetypes_custom.txt"
//   0x0063C543  CALL PHYSFS_exists (0x00B21820, cdecl)
//
// and, when that file is in the user folder, it is read over the first (0x0063C644). The game writes it with
// every type in it, so once a player has one, what the mod ships is never seen again.
//
// The CALL goes to a thunk that runs before it. When the mod's file has the comment
// `# cp_message_settings = N` and N is not the one last taken (cp_message_settings.txt in the user folder),
// the player's file is copied to messagetypes_custom.old.txt and deleted, as "Reset defaults" does
// (0x00674A70), so the game finds none. What the player changes after that is kept until the mod raises N.
//
// Display only: which messages open a popup, show an icon or pause. Nothing of the simulation changes.

namespace cp::features {

namespace {

constexpr uint32_t kExistsCallRva = 0x23C543;
constexpr uint32_t kExistsRva = 0x721820;

constexpr const char* kModFile = "interface/messagetypes.txt";
constexpr const char* kPlayerFile = "messagetypes_custom.txt";
constexpr const char* kPlayerBackup = "messagetypes_custom.old.txt";
constexpr const char* kTakenFile = "cp_message_settings.txt";

uintptr_t g_exists = 0;

std::string_view view(const std::vector<char>& data) {
    return {data.data(), data.size()};
}

void __cdecl take_mod_settings() {
    using mod_message_settings::settings_version;
    int version = settings_version(view(tgl::read_physfs(kModFile)));
    if (version == 0) {
        logf("mod_message_settings: the mod sets no version of its message settings, nothing to do");
        return;
    }
    if (settings_version(view(tgl::read_physfs(kTakenFile))) == version) {
        return;
    }
    std::vector<char> player = tgl::read_physfs(kPlayerFile);
    if (!player.empty() &&
        (!tgl::write_physfs(kPlayerBackup, view(player)) || !tgl::delete_physfs(kPlayerFile))) {
        logf("mod_message_settings: cannot replace %s, the player's settings stay", kPlayerFile);
        return;
    }
    if (!tgl::write_physfs(kTakenFile, "# cp_message_settings = " + std::to_string(version) + "\r\n")) {
        logf("mod_message_settings: cannot write %s", kTakenFile);
    }
    logf("mod_message_settings: version %d of the mod's message settings taken%s", version,
         player.empty() ? "" : ", the player's are in messagetypes_custom.old.txt");
}

__declspec(naked) void exists_thunk() {
    __asm {
        CP_SAVE_ALL
        call take_mod_settings
        CP_RESTORE_ALL
        jmp dword ptr [g_exists]
    }
}

} // namespace

void install_mod_message_settings(const Config& config) {
    if (!config.mod_message_settings) {
        logf("mod_message_settings: disabled");
        return;
    }
    g_exists = hooks::exe_addr(kExistsRva);
    if (!hooks::redirect_call(hooks::exe_addr(kExistsCallRva), g_exists,
                              reinterpret_cast<uintptr_t>(&exists_thunk))) {
        log_off("mod_message_settings: site %08X not recognised, off", hooks::listing_va(kExistsCallRva));
        return;
    }
    logf("mod_message_settings: active, new message settings of the mod replace the player's once");
}

} // namespace cp::features
