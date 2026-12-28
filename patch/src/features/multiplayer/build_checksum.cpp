#include "features/multiplayer/build_checksum.h"

#include <cstdint>

#include "features/multiplayer/build_check.h"
#include "features/multiplayer/build_report.h"
#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04 (docs/re/systems/checksum.md):
//
//   EU3App_LoadResources:
//     0x0063740C  PUSH EDI                     EDI = the checksum context
//     0x0063740D  CALL HistoryDb_Init          stdcall (context), RET 4
//   HistoryDb_Init loads the game data and adds the File_Checksum of every file to the int at
//   context+0x30 (`[ctx+0x30] += File_Checksum(...)`), then logs "Checksum is " + Checksum_ToString.
//   Checksum_ToString (0x009DA9A0, (context+0x20, std::string* out)) makes the four letters from
//   v = [ctx+0x2C] + [ctx+0x30]: 'A' + |v % 26|, then the same of v >> 4, v >> 8 and v >> 12. It is
//   called when the letters are needed: the main menu, the save screens, and the "Other Version" log line
//   of a client the host does not match (0x00A64130, which compares the two sums, not the letters).
//
// The CALL is redirected to a function that runs HistoryDb_Init and then adds build_fingerprint() (the
// plugin DLLs and their result-affecting settings, build_check.cpp) to context+0x30. Every machine with
// the same game files, plugins and settings gets the same letters; any difference gives others (but
// for a collision of the four letters). The game's own "Checksum is" line still shows the letters of
// the game files alone; the line logged here shows both.

namespace cp::features {

namespace {

constexpr uint32_t kHistoryInitCallRva = 0x23740D;  // CALL HistoryDb_Init in EU3App_LoadResources
constexpr uint32_t kHistoryInitRva = 0x2377A0;
constexpr uint32_t kChecksumSum = 0x30;   // int: the sum of the files' checksums
constexpr uint32_t kChecksumBase = 0x2C;  // int: added to it when the letters are made

uintptr_t g_original_init = 0;
uintptr_t g_context = 0;    // the checksum context, once the data is loaded
int32_t g_sum_loaded = 0;  // its sum then, with the fingerprint

int32_t& at(uintptr_t context, uint32_t offset) { return *reinterpret_cast<int32_t*>(context + offset); }

// The four letters Checksum_ToString makes of `v`.
void letters(int32_t v, char out[5]) {
    for (int i = 0; i < 4; i++) {
        int32_t r = (v >> (4 * i)) % 26;
        out[i] = static_cast<char>('A' + (r < 0 ? -r : r));
    }
    out[4] = '\0';
}

void __stdcall history_init(uintptr_t context) {
    reinterpret_cast<void(__stdcall*)(uintptr_t)>(g_original_init)(context);
    uint32_t fingerprint = build_fingerprint();
    char before[5];
    char after[5];
    letters(at(context, kChecksumBase) + at(context, kChecksumSum), before);
    at(context, kChecksumSum) =
        static_cast<int32_t>(static_cast<uint32_t>(at(context, kChecksumSum)) + fingerprint);
    letters(at(context, kChecksumBase) + at(context, kChecksumSum), after);
    g_context = context;
    g_sum_loaded = at(context, kChecksumSum);
    logf("build_checksum: checksum %s (game files) -> %s (with the plugin files and settings)", before,
         after);
}

}  // namespace

int32_t checksum_drift() {
    return g_context ? static_cast<int32_t>(static_cast<uint32_t>(at(g_context, kChecksumSum)) -
                                            static_cast<uint32_t>(g_sum_loaded))
                     : 0;
}

void install_build_checksum(const Config& config) {
    if (!config.build_checksum) {
        logf("build_checksum: disabled");
        return;
    }
    if (!hooks::chain_call_logged("build_checksum", kHistoryInitCallRva, kHistoryInitRva,
                                  reinterpret_cast<uintptr_t>(&history_init), g_original_init)) {
        return;
    }
    logf("build_checksum: active, the game's checksum also covers the plugin files and their settings");
    install_build_report();
}

}  // namespace cp::features
