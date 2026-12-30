#include "features/event_background.h"

#include <cstdint>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <vector>

#include "game/event_hooks.h"
#include "game/gui.h"
#include "game/objects.h"
#include "game/physfs.h"
#include "hooks/memory.h"
#include "log.h"

// Events and their window: docs/re/systems/events.md ("Event window", "A background command").
//
// Both hooks are in game/event_hooks.cpp.
// - The key `background` (token 0x99, which the game rejects as unexpected in an event) is kept per event.
// - After EventWindow_ctor, an event with a background gets what the constructor does for the picture: finds
//   the file (the mod's first, as SearchPaths_PickExisting), makes a TexturedSprite of
//   it and gives it to the window's `Background` element (SetSprite, vt slot 0xE0; the element owns and
//   deletes it). Display only: nothing is saved or sent.

namespace se::features {

namespace {

using game::GameString;
using game::read;
using game::vt;

// g_searchPaths: folder i of the game at +0x84 + i * 0x1C, of the mod at +0x244 + i * 0x1C (std::string);
// +0x4C = 1 mod only, 2 mod then game, else game. Folder 2 is the one the picture code takes ("gfx").
constexpr const char* kBackgroundFolder = "/pictures/events/backgrounds/";

constexpr int kTokenBackground = 0x99;
constexpr uint32_t kFindChild = 0x44;  // window vt: thiscall (const std::string* name) -> element or 0
constexpr uint32_t kSetSprite = 0xE0;  // element vt: thiscall (sprite)
constexpr const char* kBackgroundChild = "Background";
// Template of the new sprite (effect and settings; the texture comes from the file). The four event
// backgrounds of eventwindow.gfx differ only in the texture.
constexpr const char* kTemplates[] = {"GFX_event_country_bg", "GFX_event_no_image"};

// Function-local statics: first used from the event-reading hook, never under the loader lock
// (docs/CODING.md, 1). The mutex too: events may be read off the main thread.
std::mutex& g_mutex() { static std::mutex v; return v; }
using Backgrounds = std::map<uintptr_t, std::string>;
Backgrounds& g_backgrounds() {
    static Backgrounds v;
    return v;
}  // event -> file name without folder and extension
std::set<std::string>& g_reported() {
    static std::set<std::string> v;
    return v;
}                                                // missing files already logged

bool on_key(uintptr_t event, uintptr_t parser, int token) {
    if (token != kTokenBackground) {
        return false;
    }
    const char* value = reinterpret_cast<const char*>(parser + game::kParserValueText);
    std::lock_guard<std::mutex> lock(g_mutex());
    g_backgrounds()[event] = value;
    return true;
}

uintptr_t find_child(uintptr_t window, const GameString* name) {
    uintptr_t fn = vt<uintptr_t>(window, kFindChild);
    uintptr_t child;
    __asm {
        mov eax, name
        push eax
        mov ecx, window
        call fn
        mov child, eax
    }
    return child;
}

// A sprite of the file at `path`; 0 on failure.
uintptr_t make_sprite(const std::string& path) {
    for (const char* name : kTemplates) {
        if (game::find_sprite_type(name)) {
            return game::sprite_from_file(path, name);
        }
    }
    logf("event_background: none of the template sprite types is declared");
    return 0;
}

void after_window(uintptr_t event_window) {
    uintptr_t event = read<uintptr_t>(event_window + game::kEventWindowEvent);
    std::string name;
    {
        std::lock_guard<std::mutex> lock(g_mutex());
        auto it = g_backgrounds().find(event);
        if (it == g_backgrounds().end()) {
            return;
        }
        name = it->second;
    }
    uintptr_t window = read<uintptr_t>(event_window + game::kEventWindowWindow);
    if (!window) {
        return;
    }
    std::string path = game::find_picture(kBackgroundFolder, name);
    if (path.empty()) {
        std::lock_guard<std::mutex> lock(g_mutex());
        if (g_reported().insert(name).second) {
            logf("event_background: no gfx%s%s.dds or .tga (mod or game)", kBackgroundFolder, name.c_str());
        }
        return;
    }
    const std::string background = kBackgroundChild;
    GameString child_name(background);
    uintptr_t child = find_child(window, &child_name);
    if (!child) {
        logf("event_background: the event window has no '%s' element; %s not shown", kBackgroundChild,
             path.c_str());
        return;
    }
    uintptr_t sprite = make_sprite(path);
    if (!sprite) {
        return;
    }
    using SetSpriteFn = void(__fastcall*)(uintptr_t self, void*, uintptr_t sprite);
    vt<SetSpriteFn>(child, kSetSprite)(child, nullptr, sprite);
    logf("event_background: %s (Background element vtable %08X)", path.c_str(),
         hooks::listing_va_of(read<uintptr_t>(child)));
}

}  // namespace

void install_event_background(const Config& config) {
    if (!config.event_background) {
        logf("event_background: disabled");
        return;
    }
    if (!game::add_event_key(&on_key) || !game::add_event_window({nullptr, &after_window})) {
        log_off("event_background: a site of the event hooks was not recognised, off");
        return;
    }
    logf("event_background: on");
}

}  // namespace se::features
