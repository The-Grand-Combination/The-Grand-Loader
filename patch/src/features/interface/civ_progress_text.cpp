#include "features/interface/civ_progress_text.h"

#include <cstdint>
#include <string>

#include "game/string.h"
#include "game/world.h"
#include "hooks/memory.h"
#include "log.h"

// v2game.exe 3.04, CCivilizationProgressTrigger (vtable 0x00E30C10):
//
//   Slot 6 (0x008D3960) compares the country's progress with trigger+0x1C, both fractions x1000: 0.8 = 800.
//   Slot 10 (0x008D39A0, the tooltip) writes that number with Fixed_ToString and no decimals, as the
//   condition for casus belli progress does. Progress of a CB runs to 100, but this one to 1, so
//   $PERCENTAGE$ is always 0 (or 1).
//   The texts are TRIGGER_CIV_PROGRESS_LESS, and TRIGGER_CIV_PROGRESS_ATLEAST inside a NOT; the game's own
//   localisation has neither. Mods that add the first wrote a fixed "50%" in it.
//
// The two CALLs of LocalizeWithValue (0x008D3A2D in a NOT, 0x008D3B04) go to a thunk: ECX = the variable's
// name, EDX = the key, stack = (out, value) strings, cleaned by the caller, and ESI = the trigger. It
// passes the real percentage. A text that then does not show it (a fixed number, or no text at all) is
// replaced by the localised name of the modifier and the percentage. Only the text changes: the evaluation
// was always right.

namespace cp::features {

namespace {

constexpr uint32_t kNegatedCallRva = 0x4D3A2D;
constexpr uint32_t kPlainCallRva = 0x4D3B04;
constexpr uint32_t kLocalizeWithValueRva = 0x2C180;  // fastcall-like (var, key; out, value), caller cleans
constexpr uint32_t kTriggerValue = 0x1C;             // int, x1000

const char kNegatedKey[] = "TRIGGER_CIV_PROGRESS_ATLEAST";
const char kNameKey[] = "MODIFIER_CIVILIZATION_PROGRESS";
const char kDefaultName[] = "Civilization Progress";

uintptr_t g_localize = 0;
uintptr_t g_assign = 0;

void localize(const char* variable, const char* key, void* result, const void* value) {
    uintptr_t target = g_localize;
    __asm {
        push value
        push result
        mov ecx, variable
        mov edx, key
        call target
        add esp, 8
    }
}

void assign(void* string, const std::string& text) {
    game::GameString view(text);
    using AssignFn = void(__thiscall*)(void*, const game::GameString*, size_t, size_t);
    reinterpret_cast<AssignFn>(g_assign)(string, &view, 0, SIZE_MAX);
}

// 800 -> "80", 125 -> "12.5"
std::string percent(int thousandths) {
    std::string text = std::to_string(thousandths / 10);
    if (int tenth = thousandths % 10) {
        text += "." + std::to_string(tenth < 0 ? -tenth : tenth);
    }
    return text;
}

// True when `number` stands in `text` as a number of its own, not as a part of another.
bool shows(const std::string& text, const std::string& number) {
    auto is_part = [](char c) { return (c >= '0' && c <= '9') || c == '.'; };
    for (size_t at = text.find(number); at != std::string::npos; at = text.find(number, at + 1)) {
        size_t end = at + number.size();
        bool digit_after = end < text.size() && text[end] >= '0' && text[end] <= '9';
        bool decimals_after = end + 1 < text.size() && text[end] == '.' && is_part(text[end + 1]);
        if ((at == 0 || !is_part(text[at - 1])) && !digit_after && !decimals_after) {
            return true;
        }
    }
    return false;
}

void* __stdcall describe(const char* variable, const char* key, void* out, void* value, uintptr_t trigger) {
    const std::string number = percent(static_cast<int>(game::read32(trigger + kTriggerValue)));
    assign(value, number);
    localize(variable, key, out, value);
    if (shows(game::GameString::copy(reinterpret_cast<uintptr_t>(out)), number)) {
        return out;
    }
    game::GameString name_buffer;
    localize(variable, kNameKey, &name_buffer, value);
    std::string name(name_buffer.c_str(), name_buffer.size);
    if (name_buffer.capacity > game::GameString::kInlineCapacity) {
        game::release(const_cast<char*>(name_buffer.ptr));
    }
    if (name.empty() || name == kNameKey) {
        name = kDefaultName;
    }
    const char* below = std::string(key) == kNegatedKey ? "< " : "";
    assign(out, name + ": \xA7Y" + below + number + "%\xA7W");
    return out;
}

// Returns `out` in EAX, as the replaced function; the caller removes the two stack arguments.
__declspec(naked) void describe_thunk() {
    __asm {
        push esi
        push dword ptr [esp + 12]
        push dword ptr [esp + 12]
        push edx
        push ecx
        call describe
        ret
    }
}

}  // namespace

void install_civ_progress_text(const Config& config) {
    if (!config.fix_civilization_progress_text) {
        logf("fix_civilization_progress_text: disabled");
        return;
    }
    g_localize = hooks::exe_addr(kLocalizeWithValueRva);
    g_assign = hooks::exe_addr(game::kStringAssignRva);
    for (uint32_t site : {kNegatedCallRva, kPlainCallRva}) {
        if (hooks::call_target(hooks::exe_addr(site)) != g_localize) {
            log_off("fix_civilization_progress_text: site %08X not recognised, off", hooks::listing_va(site));
            return;
        }
    }
    bool done = true;
    for (uint32_t site : {kNegatedCallRva, kPlainCallRva}) {
        done = hooks::redirect_call(hooks::exe_addr(site), g_localize,
                                    reinterpret_cast<uintptr_t>(&describe_thunk)) && done;
    }
    logf("fix_civilization_progress_text: active%s, civilization_progress shows the percentage it asks for",
         done ? "" : " on one of 2 sites");
}

}  // namespace cp::features
