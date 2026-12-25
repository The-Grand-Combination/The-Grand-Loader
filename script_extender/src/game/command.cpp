#include "game/command.h"

#include "game/objects.h"

namespace se::game {

namespace {

// CInGameIdler (world+0xB24): vt[0x44] -> +0x38 network session, vt[0x18] NetSession_QueueCommand (command)
constexpr uint32_t kIdlerSessionOwner = 0x44;

} // namespace

uintptr_t command_session() {
    uintptr_t idler = read<uintptr_t>(world() + kWorldIdler);
    if (!idler) {
        return 0;
    }
    using PtrMethod = uintptr_t(__fastcall*)(uintptr_t, void*);
    uintptr_t owner = vt<PtrMethod>(idler, kIdlerSessionOwner)(idler, nullptr);
    return owner ? read<uintptr_t>(owner + kSessionOwnerSession) : 0;
}

void post_command(uintptr_t session, uintptr_t command) {
    using Queue = void(__fastcall*)(uintptr_t, void*, uintptr_t);
    vt<Queue>(session, kSessionQueueCommand)(session, nullptr, command);
}

} // namespace se::game
