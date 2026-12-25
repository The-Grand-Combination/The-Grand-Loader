#include <windows.h>

#include <algorithm>
#include <cstdint>
#include <fstream>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "features/treaty_ui/internal.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "game/script.h"
#include "game/script_text.h"
#include "hooks/memory.h"
#include "hooks/thunk.h"
#include "log.h"

// Treaty screens: docs/re/systems/treaties.md ("Screens").
//
// - Loading, with the game's per-file sequence (FileReader, ParserBlock, (target+4)->vt[0xC]): the
//   plugin's interface/*.gfx at the end of the game's .gfx loop (0x00635D89), so the sprites get the same
//   later setup as the game's (parsed after it, a sprite has no texture at +0xD0 and drawing it
//   crashes); its interface/*.gui before the CALL Gui_Finalize at 0x0063690D.
// - Answers: the accepted / declined messages are keyed SE_TREATY_<THEY|WE|OTHER>_<ACCEPT|DECLINE> (the
//   action's name + the suffix CDiplomaticActionCommand_Execute adds). interface/se_messagetypes.txt adds
//   those types (copies of the PEACE_* ones) right after interface/messagetypes.txt is read, and their
//   texts (<type>_1.._6, _HEADER, _LOG, ...) go from our CSV into the game's localisation table, as
//   Localize does for a missing key (Localisation_GetOrInsert, then Localisation_AddVariant).
// - Treaty CBs: common/se_treaty_cbs.txt of the plugin is appended to the cb_types.txt the game would read
//   (the -mod= folder's, else the game's; game::game_file), into common/se_cb_types.generated.txt, which
//   CBManager_Load then parses (it clears the CB list first, so a second call cannot add to it). Their names
//   and descriptions come from our CSV into the game's localisation table, as the message texts do.

namespace se::features::treaty_ui {

namespace {

using game::fn;
using game::GameString;
using game::read;
using game::vt;

constexpr uint32_t kGfxLoopEnd = 0x00635D89; // after the last .gfx: MOV EDX,[EBP-0x40]; MOV ECX,[EDX+0x128]
constexpr uint8_t kGfxLoopEndBytes[] = {0x8B, 0x55, 0xC0, 0x8B, 0x8A, 0x28, 0x01, 0x00, 0x00};
constexpr uint32_t kGuiFinalizeCall = 0x0063690D;  // CALL Gui_Finalize; EDI = the application
constexpr uint32_t kMessageTypesCall = 0x0063C4AA; // CALL MessageTypes_Read for interface/messagetypes.txt
constexpr uint32_t kMessageTypesRead = 0x006A4FA0; // stdcall (manager, block); deletes the block when done
constexpr uint32_t kMessageManager = 0x006A4F40;   // () -> the message-type manager
constexpr uint32_t kLocalisation = 0x0131C99C;     // g_localisation
constexpr uint32_t kLocalisationTable = 0x48;
constexpr uint32_t kStringHashMapFind = 0x00A727A0;       // EAX = table, (const std::string*) -> pair or 0
constexpr uint32_t kLocalisationGetOrInsert = 0x009AD930; // ESI = key, EDI = localisation -> value
// stdcall (value, const std::string* text, selector*)
constexpr uint32_t kLocalisationAddVariant = 0x009AB900;
constexpr uint32_t kGuiFinalize = 0x009A4190;
constexpr uint32_t kAppGfx = 0x11C;
constexpr uint32_t kAppGui = 0x120;
constexpr uint32_t kReadBlock = 0x0C; // (target+4)->vt[0xC](block)

uintptr_t g_gui_finalize = 0;
uintptr_t g_gfx_back = 0; // kGfxLoopEnd + 9
uintptr_t g_message_types_read = 0;

// The plugin folder as a PhysFS path (the game folder is the PhysFS root), e.g. "mod/script_extender".
std::string plugin_physfs_dir() {
    std::string relative = game::game_relative(host().plugin_dir);
    return relative.empty() ? "mod/script_extender" : relative;
}

std::vector<std::string> files(const wchar_t* pattern) {
    std::vector<std::string> out;
    WIN32_FIND_DATAW data;
    HANDLE h = FindFirstFileW((std::wstring(host().plugin_dir) + L"\\interface\\" + pattern).c_str(), &data);
    if (h == INVALID_HANDLE_VALUE) {
        return out;
    }
    do {
        std::string name;
        for (const wchar_t* c = data.cFileName; *c; ++c) {
            name += static_cast<char>(*c);
        }
        out.push_back(name);
    } while (FindNextFileW(h, &data));
    FindClose(h);
    std::sort(out.begin(), out.end());
    return out;
}

// One file into `target` (the sprite database or the GUI), as EU3App_LoadResources does.
void parse_file(uintptr_t target, const std::string& path) {
    uintptr_t block = game::parser_block(path);
    if (!block) {
        return;
    }
    uintptr_t reader_iface = target + 4;
    using ReadFn = void(__fastcall*)(uintptr_t, void*, uintptr_t);
    vt<ReadFn>(reader_iface, kReadBlock)(reader_iface, nullptr, block);
    using DeleteFn = void(__fastcall*)(uintptr_t, void*, int);
    vt<DeleteFn>(block, 0)(block, nullptr, 1);
    logf("treaty: loaded %s", path.c_str());
}

// --- Treaty answer messages ----------------------------------------------------------------------

const char* const kMessageTypes[] = {"SE_TREATY_THEY_ACCEPT",  "SE_TREATY_WE_ACCEPT",
                                     "SE_TREATY_OTHER_ACCEPT", "SE_TREATY_THEY_DECLINE",
                                     "SE_TREATY_WE_DECLINE",   "SE_TREATY_OTHER_DECLINE"};
const char* const kMessageSuffixes[] = {"_HEADER", "_1",    "_2",    "_3",    "_4",   "_5",    "_6",
                                        "_LOG",    "_BTN1", "_BTN2", "_BTN3", "_MAP", "_SETUP"};

// Replaces the CALL MessageTypes_Read of interface/messagetypes.txt: reads ours after it.
int __stdcall read_message_types(uintptr_t manager, uintptr_t block) {
    using ReadFn = int(__stdcall*)(uintptr_t, uintptr_t);
    int result = reinterpret_cast<ReadFn>(g_message_types_read)(manager, block);
    std::string path = plugin_physfs_dir() + "/interface/se_messagetypes.txt";
    if (uintptr_t ours = game::parser_block(path)) {
        uintptr_t mgr = fn<uintptr_t(__cdecl*)()>(kMessageManager)();
        int r = reinterpret_cast<ReadFn>(g_message_types_read)(mgr, ours);
        logf("treaty: loaded %s (%d)", path.c_str(), r);
    }
    return result;
}

uintptr_t localisation_find(uintptr_t localisation, const std::string& key) {
    GameString game_key(key);
    const GameString* key_ptr = &game_key;
    uintptr_t table = localisation + kLocalisationTable;
    uintptr_t find = hooks::exe_va(kStringHashMapFind);
    uintptr_t pair;
    __asm {
        mov eax, table
        push key_ptr
        call find
        mov pair, eax
    }
    return pair;
}

// CBs with `po_demand_province = yes` (demand_province): their terms take one province, so the editor
// lists provinces for them and states for the others. Read from the cb_types.txt text CBManager_Load gets,
// since after loading such a CB has the same peace options as a po_demand_state one. A function-local
// static: built from the CBManager_Load hook, never under the loader lock (docs/CODING.md, 1).
std::vector<std::string>& g_province_cbs() {
    static std::vector<std::string> v;
    return v;
}

} // namespace

bool takes_one_province(uintptr_t cb) {
    std::string name = GameString::copy(cb + game::kCbName);
    return std::find(g_province_cbs().begin(), g_province_cbs().end(), name) != g_province_cbs().end();
}

// The texts of the answer messages and of the treaty CBs (name, _desc, _setup, _short), from our CSV into
// the game's table; keys the game already has stay. Cheap when they are all there; called before anything
// can show one.
void ensure_message_texts() {
    uintptr_t localisation = read<uintptr_t>(hooks::exe_va(kLocalisation));
    if (!localisation) {
        return;
    }
    std::vector<std::string> keys;
    for (const char* type : kMessageTypes) {
        for (const char* suffix : kMessageSuffixes) {
            keys.push_back(std::string(type) + suffix);
        }
    }
    for (uintptr_t cb : treaty::treaty_cbs()) {
        std::string name = GameString::copy(cb + game::kCbName);
        for (const char* suffix : {"", "_desc", "_setup", "_short"}) {
            keys.push_back(name + suffix);
        }
    }
    std::vector<std::string> missing;
    for (const std::string& key : keys) {
        if (!localisation_find(localisation, key)) {
            missing.push_back(key);
        }
    }
    if (missing.empty()) {
        return;
    }
    std::map<std::string, std::string> texts = game::read_localisation(missing);
    uintptr_t get_or_insert = hooks::exe_va(kLocalisationGetOrInsert);
    uintptr_t add_variant = hooks::exe_va(kLocalisationAddVariant);
    int added = 0;
    for (const auto& [key, text] : texts) {
        GameString game_key(key);
        const GameString* key_ptr = &game_key;
        uintptr_t value;
        __asm {
            push esi
            push edi
            mov esi, key_ptr
            mov edi, localisation
            call get_or_insert
            mov value, eax
            pop edi
            pop esi
        }
        GameString game_text(text);
        uint32_t selector[4] = {0, 0, 0, 0}; // what Localize passes for a key it inserts
        using AddFn = void(__stdcall*)(uintptr_t, const GameString*, const uint32_t*);
        reinterpret_cast<AddFn>(add_variant)(value, &game_text, selector);
        ++added;
    }
    logf("treaty: %d texts added to the localisation", added);
}

uintptr_t merged_cb_block() {
    std::wstring plugin = host().plugin_dir;
    std::ifstream ours_in(plugin + L"\\common\\se_treaty_cbs.txt", std::ios::binary);
    if (!ours_in) {
        logf("treaty: no common/se_treaty_cbs.txt in the plugin folder; only the mod's treaty CBs");
        return 0;
    }
    std::string ours((std::istreambuf_iterator<char>(ours_in)), std::istreambuf_iterator<char>());
    // The cb_types.txt the game reads: the mod's (from -mod= on the command line), else the game's.
    std::wstring windows_source = game::game_file(L"common\\cb_types.txt");
    std::string source;
    for (wchar_t c : windows_source) {
        source += static_cast<char>(c);
    }
    std::ifstream game_in(windows_source, std::ios::binary);
    if (windows_source.empty() || !game_in) {
        logf("treaty: no cb_types.txt found; treaty CBs of the plugin not loaded");
        return 0;
    }
    std::string game_text((std::istreambuf_iterator<char>(game_in)), std::istreambuf_iterator<char>());
    g_province_cbs() = game::blocks_with_yes(game_text + "\n" + ours, "po_demand_province");
    logf("treaty: %u CBs with po_demand_province (listed by province)",
         static_cast<unsigned>(g_province_cbs().size()));
    std::ofstream out(plugin + L"\\common\\se_cb_types.generated.txt", std::ios::binary | std::ios::trunc);
    out << game_text << "\r\n\r\n# --- Script Extender: common/se_treaty_cbs.txt ---\r\n" << ours << "\r\n";
    out.close();
    if (!out) {
        logf("treaty: could not write common/se_cb_types.generated.txt; treaty CBs of the plugin not loaded");
        return 0;
    }
    std::string merged = plugin_physfs_dir() + "/common/se_cb_types.generated.txt";
    logf("treaty: CBs from %s + common/se_treaty_cbs.txt", source.c_str());
    return game::parser_block(merged);
}

namespace {

void __stdcall load_gfx(uintptr_t app) {
    std::string dir = plugin_physfs_dir() + "/interface/";
    if (uintptr_t gfx = read<uintptr_t>(app + kAppGfx)) {
        for (const std::string& name : files(L"*.gfx")) {
            parse_file(gfx, dir + name);
        }
    }
}

// Jumped to from kGfxLoopEnd (EBP = EU3App_LoadResources' frame, [EBP-0x40] = the application).
__declspec(naked) void gfx_thunk() {
    __asm {
        SE_SAVE_ALL
        push dword ptr [ebp - 0x40]
        call load_gfx
        SE_RESTORE_ALL
        mov edx, [ebp - 0x40]
        mov ecx, [edx + 0x128]
        jmp g_gfx_back
    }
}

void __stdcall load_files(uintptr_t app) {
    ensure_message_texts();
    std::string dir = plugin_physfs_dir() + "/interface/";
    uintptr_t gui = read<uintptr_t>(app + kAppGui);
    if (gui) {
        for (const std::string& name : files(L"*.gui")) {
            parse_file(gui, dir + name);
        }
    }
}

__declspec(naked) void finalize_thunk() {
    __asm {
        SE_SAVE_ALL
        push edi
        call load_files
        SE_RESTORE_ALL
        jmp g_gui_finalize
    }
}

} // namespace

bool install_loading() {
    g_message_types_read = hooks::exe_va(kMessageTypesRead);
    if (!hooks::redirect_call(hooks::exe_va(kMessageTypesCall), g_message_types_read,
                              reinterpret_cast<uintptr_t>(&read_message_types))) {
        logf("treaty: the message types call at %08X is not the expected one; no answer messages",
             kMessageTypesCall);
    }
    g_gfx_back = hooks::exe_va(kGfxLoopEnd) + sizeof(kGfxLoopEndBytes);
    if (!hooks::jump_hook(hooks::exe_va(kGfxLoopEnd), kGfxLoopEndBytes, sizeof(kGfxLoopEndBytes),
                          reinterpret_cast<uintptr_t>(&gfx_thunk))) {
        logf("treaty: the end of the .gfx loop at %08X is not the expected one", kGfxLoopEnd);
        return false;
    }
    g_gui_finalize = hooks::exe_va(kGuiFinalize);
    if (!hooks::redirect_call(hooks::exe_va(kGuiFinalizeCall), g_gui_finalize,
                              reinterpret_cast<uintptr_t>(&finalize_thunk))) {
        logf("treaty: the Gui_Finalize call at %08X is not the expected one", kGuiFinalizeCall);
        return false;
    }
    return true;
}

} // namespace se::features::treaty_ui
