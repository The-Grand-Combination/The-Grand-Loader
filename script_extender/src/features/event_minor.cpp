#include "features/event_minor.h"

#include <algorithm>
#include <chrono>
#include <climits>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <list>
#include <map>
#include <mutex>
#include <random>
#include <set>
#include <string>
#include <vector>

#include "tgl/support/picture_sprite.h"

#include "game/event_hooks.h"
#include "game/gui.h"
#include "game/objects.h"
#include "game/physfs.h"
#include "game/plugin_interface.h"
#include "game/script.h"
#include "game/text_fit.h"
#include "hooks/memory.h"
#include "log.h"

// Events and their window: docs/re/systems/events.md ("Event window", "Pause and expiry").
//
// The game builds the window of the event as always (EventWindow_ctor, so its texts, picture and options
// are the game's); right after, that window is hidden and the notice of interface/se_minor_event.gui
// shown. The CEventWindow stays in the idler's dialog list, whose per-frame call (GuiOwner_UpdateDialogs)
// drives the rest:
//
// - Pause: the game stands still while idler+0x178, the number of open event windows, is above 0 (single
//   player, 0x006556BB). The constructor adds one (idler vt[0xC0]) and the destructor takes it away
//   (vt[0xC4]). A minor event gives its one back at once, also for when it is opened, and takes it again
//   just before the destructor.
// - CEventWindow slot 1 (0x008AE030, thiscall, AL = the dialog stays) is replaced: for a notice it counts
//   the time, opens the event after a click, or answers it. The original chooses option 0 once the game
//   date passes window+0xC4 (four months after the event): it does not run for a notice, and for an opened
//   minor event, during which the time goes on, that date is moved ahead every frame.
// - The answer is a click on an option: its mouse-over mark (+0x38), by which the game's own handler
//   (0x008AE150) finds it, and that handler, which sends CSelectEventOptionCommand as for any click. The
//   random choice is made on this machine only and travels in that command, so it is safe in multiplayer;
//   the game's random numbers are not used.
// - Slot 0 (0x008AB600, the destructor) is replaced to drop the notice with its event.
//
// A right click on a notice answers it at once, as when its time is over.
//
// The click handlers only mark the notice: its window is not destroyed from inside its own button.

namespace se::features {

namespace {

using game::GameString;
using game::read;
using game::vt;

constexpr uint32_t kWindowVtable = 0x00E2CDB8;  // CEventWindow_vftable
constexpr uint32_t kDestroy = 0x008AB600;       // slot 0: thiscall (flags), RET 4
constexpr uint32_t kUpdate = 0x008AE030;        // slot 1
constexpr uint32_t kOnOptionClick = 0x008AE150; // thiscall (event window): chooses the hovered option
constexpr uint32_t kEventWindowOpen = 0x58;     // u8, 0 once answered
constexpr uint32_t kEventWindowOptions = 0xB4;  // list {button, previous, next}
constexpr uint32_t kEventWindowExpiry = 0xC4;   // date (hours)
constexpr uint32_t kNodeNext = 0x08;
constexpr uint32_t kButtonHovered = 0x38; // u8
constexpr int kExpiryHours = 120 * 24;    // about the four months the constructor gives

// CInGameIdler
constexpr uint32_t kIdlerPauseAdd = 0xC0; // vtable slots: ++ and -- of +0x178
constexpr uint32_t kIdlerPauseRemove = 0xC4;
constexpr uint32_t kIdlerIsPaused = 0x158;
constexpr uint32_t kIdlerNoAutoPause = 0x5C; // u8
constexpr uint32_t kIdlerPauseCount = 0x178;
constexpr uint32_t kAutoPauseEnabled = 0x00F07DA6; // u8
constexpr uint32_t kSettingsGet = 0x00475500;      // () -> the settings
constexpr uint32_t kSettingsAutoPause = 0xA1;      // u8

constexpr const char* kGuiFile = "se_minor_event.gui";
constexpr const char* kNoticeType = "se_minor_event";
constexpr const char* kStepPosition = "se_minor_event_step";
constexpr int kPlaces = 2;     // more notices than this lie on top of others
constexpr int kTopMargin = 20; // the highest a notice may start

// The text boxes of the .gui: change both together.
struct TextBox {
    const char* font;
    int average; // pixels of a character, for one the font file does not give
    int width;   // pixels, a few less than maxWidth
    int lines;
};
constexpr TextBox kTitleBox{"gfx/fonts/vic_32.fnt", 11, 306, 2};
constexpr TextBox kTextBox{"gfx/fonts/vic_18.fnt", 6, 306, 4};

// The event's picture: shrunk to fit this box of the .gui, in pixels.
constexpr float kPictureWidth = 273;
constexpr float kPictureHeight = 107;
constexpr const char* kPictureFolder = "/pictures/events/";
constexpr const char* kPictureTemplate = "GFX_se_minor_picture"; // drawn as it is without a picture
constexpr uint32_t kEventPicture = 0x184;                        // CEvent: std::string

// What EventWindow_ctor puts between the description and the list of the immediate effects (0x008AA951).
constexpr const char* kImmediateMark = "\n\n\xA7W";

constexpr double kLongestFrame = 1.0; // seconds: a freeze (autosave, loading) does not use up the time

using Clock = std::chrono::steady_clock;

struct Notice {
    uintptr_t dialog = 0; // CEventWindow
    uintptr_t window = 0; // ours
    game::Glue glue;
    int x = 0; // where the .gui puts the first one
    int y = 0;
    int place = -1;   // 0 = the lowest
    int seconds = -1; // as last written
    double shown = 0;
    Clock::time_point last;
    bool clicked = false;
    bool dismissed = false; // right click
};

// Function-local statics: first used from a hook, never under the loader lock (docs/CODING.md, 1). A list:
// the buttons keep the address of the glue. Oldest first; main thread only.
std::list<Notice>& g_notices() {
    static std::list<Notice> v;
    return v;
}
std::mutex& g_mutex() { // events may be read off the main thread
    static std::mutex v;
    return v;
}
std::set<uintptr_t>& g_minor_events() {
    static std::set<uintptr_t> v;
    return v;
}

// The windows (CEventWindow) of minor events the player opened. Main thread only.
std::set<uintptr_t>& g_opened() {
    static std::set<uintptr_t> v;
    return v;
}

int g_lifetime = 0; // seconds

using DestroyFn = uintptr_t(__fastcall*)(uintptr_t dialog, void*, int flags);
using UpdateFn = uint8_t(__fastcall*)(uintptr_t dialog, void*);
using PlainFn = void(__fastcall*)(uintptr_t, void*);

bool on_key(uintptr_t event, uintptr_t parser, int) {
    // `minor` is not a keyword of the game: it is known by its text.
    if (std::strcmp(reinterpret_cast<const char*>(parser + game::kParserKeyText), "minor") != 0) {
        return false;
    }
    std::lock_guard<std::mutex> lock(g_mutex());
    if (read<int>(parser + game::kParserValueToken) == game::kTokenYes) {
        g_minor_events().insert(event);
    } else {
        g_minor_events().erase(event);
        game::skip_value(parser);
    }
    return true;
}

uintptr_t idler() {
    return read<uintptr_t>(game::world() + game::kWorldIdler);
}

void count_for_pause(bool add) {
    game::button_call(idler(), add ? kIdlerPauseAdd : kIdlerPauseRemove);
}

// Whether game time stands still, as CInGameIdler_Update decides it (0x006556BB..0x006556F8).
bool time_stands_still() {
    uintptr_t ui = idler();
    if (vt<bool(__fastcall*)(uintptr_t, void*)>(ui, kIdlerIsPaused)(ui, nullptr)) {
        return true;
    }
    if (read<uint8_t>(ui + kIdlerNoAutoPause) || read<int>(ui + kIdlerPauseCount) <= 0 ||
        !read<uint8_t>(hooks::exe_va(kAutoPauseEnabled))) {
        return false;
    }
    return read<uint8_t>(game::fn<uintptr_t(__cdecl*)()>(kSettingsGet)() + kSettingsAutoPause) != 0;
}

// `text` cut to what `box` shows. The widths are read once per box: its font does not change.
std::string fit(const std::string& text, const TextBox& box) {
    static std::map<const TextBox*, game::FontWidths> cache;
    auto it = cache.find(&box);
    if (it == cache.end()) {
        std::vector<char> fnt = game::read_physfs(box.font);
        if (fnt.empty()) {
            logf("event_minor: %s not found; its text is cut by an estimate", box.font);
        }
        it = cache.emplace(&box, game::parse_font_widths({fnt.data(), fnt.size()}, box.average)).first;
    }
    return game::fit_text(text, it->second, box.width, box.lines);
}

std::string shown_text(uintptr_t window, const char* name) {
    return game::textbox_text(game::find(window, game::kFindTextBox, name));
}

// The event's own text, without the effects of `immediate` the window lists after it.
std::string description(uintptr_t window) {
    std::string text = shown_text(window, "Description");
    size_t mark = text.rfind(kImmediateMark);
    return mark == std::string::npos ? text : text.substr(0, mark);
}

// The event's picture, at the size of its file (those of province events are smaller), shrunk to its box and
// centred in it.
void show_picture(uintptr_t window, uintptr_t event) {
    std::string name = GameString::copy(event + kEventPicture);
    std::string path = name.empty() ? name : game::find_picture(kPictureFolder, name);
    uintptr_t icon = game::find(window, game::kFindIcon, "se_minor_picture");
    uintptr_t sprite = icon && !path.empty() ? game::sprite_from_file(path, kPictureTemplate) : 0;
    if (!sprite) {
        return;
    }
    tgl::PictureSize size = tgl::sprite_size(sprite);
    tgl::PictureSize file = tgl::picture_file_size(path);
    if (tgl::set_sprite_size(sprite, file)) {
        size = file;
    }
    float scale = 1;
    if (size.width > 0 && size.height > 0) {
        scale = std::min(kPictureWidth / size.width, kPictureHeight / size.height);
    }
    game::set_icon_sprite(icon, sprite, scale);
    game::move_icon(icon, static_cast<int>((kPictureWidth - size.width * scale) / 2),
                    static_cast<int>((kPictureHeight - size.height * scale) / 2));
}

void write(uintptr_t window, const char* name, const std::string& text) {
    game::set_text(game::find(window, game::kFindTextBox, name), text);
}

int notices_at(int place) {
    return static_cast<int>(std::count_if(g_notices().begin(), g_notices().end(),
                                          [&](const Notice& n) { return n.place == place; }));
}

void put_at(Notice& notice, int place) {
    int step_x = 0;
    int step_y = 0;
    game::gui_position(kStepPosition, step_x, step_y);
    notice.place = place;
    game::place_window(notice.window, notice.x + place * step_x, notice.y + place * step_y);
}

// The notices use kPlaces places, one above the other from the .gui's position; one more goes over those of
// the place with the fewest. (Only the first place when the screen has no room for the others.)
void place_new(Notice& notice) {
    int step_x = 0;
    int step_y = 0;
    game::gui_position(kStepPosition, step_x, step_y);
    int best = 0;
    for (int place = 1; place < kPlaces && notice.y + place * step_y >= kTopMargin; ++place) {
        if (notices_at(place) < notices_at(best)) {
            best = place;
        }
    }
    put_at(notice, best);
}

// A place left empty takes the notice lying lowest (the oldest) where there are several.
void fill_place(int place) {
    if (place < 0 || notices_at(place) > 0) {
        return;
    }
    for (Notice& notice : g_notices()) {
        if (notices_at(notice.place) > 1) {
            put_at(notice, place);
            return;
        }
    }
}

void __fastcall on_click(uintptr_t notice, void*, uintptr_t) {
    reinterpret_cast<Notice*>(notice)->clicked = true;
}

void __fastcall on_right_click(uintptr_t notice, void*, uintptr_t) {
    reinterpret_cast<Notice*>(notice)->dismissed = true;
}

Notice* find_notice(uintptr_t dialog) {
    for (Notice& notice : g_notices()) {
        if (notice.dialog == dialog) {
            return &notice;
        }
    }
    return nullptr;
}

// The notice goes away; its event stays.
void drop(const Notice& notice) {
    game::observe(game::find(notice.window, game::kFindButton, "se_minor_open"),
                  const_cast<game::Glue*>(&notice.glue), false);
    game::destroy_window(notice.window);
    int place = notice.place;
    g_notices().remove_if([&](const Notice& n) { return &n == &notice; });
    fill_place(place);
}

void after_window(uintptr_t dialog) {
    uintptr_t event = read<uintptr_t>(dialog + game::kEventWindowEvent);
    {
        std::lock_guard<std::mutex> lock(g_mutex());
        if (!g_minor_events().count(event)) {
            return;
        }
    }
    uintptr_t event_window = read<uintptr_t>(dialog + game::kEventWindowWindow);
    uintptr_t window = event_window && game::plugin_gui_loaded(kGuiFile) ? game::make_window(kNoticeType) : 0;
    if (!window) {
        logf("event_minor: no notice window (interface/%s); the event opens as usual", kGuiFile);
        return;
    }
    write(window, "se_minor_title", fit(shown_text(event_window, "Title"), kTitleBox));
    write(window, "se_minor_text", fit(description(event_window), kTextBox));
    show_picture(window, event);
    game::show_window(event_window, false);
    game::show_window(window, true);
    count_for_pause(false);

    Notice& notice = g_notices().emplace_back();
    notice.dialog = dialog;
    notice.window = window;
    game::window_position(window, notice.x, notice.y);
    notice.last = Clock::now();
    game::init_glue(notice.glue, reinterpret_cast<uintptr_t>(&notice), &on_click);
    notice.glue.handlers[game::kGlueRightClick] = reinterpret_cast<uintptr_t>(&on_right_click);
    game::observe(game::find(window, game::kFindButton, "se_minor_open"), &notice.glue, true);
    place_new(notice);
}

// From now on a normal event window, except that it does not pause and waits for as long as it takes.
void open_event(const Notice& notice) {
    uintptr_t dialog = notice.dialog;
    drop(notice);
    g_opened().insert(dialog);
    uintptr_t window = read<uintptr_t>(dialog + game::kEventWindowWindow);
    game::show_window(window, true);
    game::raise_window(window);
}

// False when the event has no option to choose.
bool choose_at_random(uintptr_t dialog) {
    std::vector<uintptr_t> options;
    for (uintptr_t node = read<uintptr_t>(dialog + kEventWindowOptions); node;
         node = read<uintptr_t>(node + kNodeNext)) {
        options.push_back(read<uintptr_t>(node));
    }
    if (options.empty()) {
        return false;
    }
    static std::mt19937 random{std::random_device{}()};
    size_t chosen = std::uniform_int_distribution<size_t>(0, options.size() - 1)(random);
    for (size_t i = 0; i < options.size(); ++i) {
        *reinterpret_cast<uint8_t*>(options[i] + kButtonHovered) = i == chosen;
    }
    game::fn<PlainFn>(kOnOptionClick)(dialog, nullptr);
    return true;
}

uint8_t __fastcall update(uintptr_t dialog, void*) {
    Notice* notice = find_notice(dialog);
    if (notice) {
        Clock::time_point now = Clock::now();
        double elapsed = std::chrono::duration<double>(now - notice->last).count();
        notice->last = now;
        if (!time_stands_still()) {
            notice->shown += std::min(elapsed, kLongestFrame);
        }
        bool expired = notice->dismissed || notice->shown >= g_lifetime;
        if (!notice->clicked && !(expired && !choose_at_random(dialog))) {
            int left = static_cast<int>(std::ceil(g_lifetime - notice->shown));
            if (left != notice->seconds && !expired) {
                notice->seconds = left;
                write(notice->window, "se_minor_timer", "(" + std::to_string(left) + ")");
            }
            return read<uint8_t>(dialog + kEventWindowOpen);
        }
        open_event(*notice);
    }
    if (g_opened().count(dialog)) {
        *reinterpret_cast<int*>(dialog + kEventWindowExpiry) =
            read<int>(game::world() + game::kWorldDate) + kExpiryHours;
    }
    return game::fn<UpdateFn>(kUpdate)(dialog, nullptr);
}

uintptr_t __fastcall destroy(uintptr_t dialog, void*, int flags) {
    if (const Notice* notice = find_notice(dialog)) {
        drop(*notice);
        count_for_pause(true);
    } else if (g_opened().erase(dialog)) {
        count_for_pause(true);
    }
    return game::fn<DestroyFn>(kDestroy)(dialog, nullptr, flags);
}

} // namespace

void install_event_minor(const Config& config) {
    if (!config.event_minor) {
        logf("event_minor: disabled");
        return;
    }
    g_lifetime = config.event_minor_seconds;
    if (!game::load_plugin_gfx() || !game::load_plugin_gui()) {
        log_off("event_minor: the plugin's interface files cannot be loaded, off");
        return;
    }
    uintptr_t slots = hooks::exe_va(kWindowVtable);
    uintptr_t original_destroy = hooks::exe_va(kDestroy);
    if (!hooks::replace_pointer(slots, original_destroy, reinterpret_cast<uintptr_t>(&destroy))) {
        log_off("event_minor: site %08X not recognised, off", kWindowVtable);
        return;
    }
    // Without notices both replacements only call the original, so a later refusal leaves nothing to undo.
    if (!hooks::replace_pointer(slots + 4, hooks::exe_va(kUpdate), reinterpret_cast<uintptr_t>(&update))) {
        log_off("event_minor: site %08X not recognised, off", kWindowVtable + 4);
        return;
    }
    if (!game::add_event_key(&on_key) || !game::add_event_window({nullptr, &after_window})) {
        log_off("event_minor: a site of the event hooks was not recognised, off");
        return;
    }
    logf("event_minor: active, minor events answer themselves after %d seconds of running game", g_lifetime);
}

} // namespace se::features
