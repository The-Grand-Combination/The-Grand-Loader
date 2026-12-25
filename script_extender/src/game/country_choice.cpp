#include "game/country_choice.h"

#include <cstring>

#include "game/effects.h"
#include "game/objects.h"
#include "hooks/memory.h"

namespace se::game {

namespace {

constexpr uint32_t kClrCountryFlagVtable = 0x00E2ACC0;  // CClrCountryFlagEffect, 0x3C bytes
constexpr uint32_t kEffectBytes = 0x3C;

// CFlags: tree nodes {entry, ?, left +0x08, next +0x0C, right +0x10}
constexpr uint32_t kFlagsRoot = 0x04;
constexpr uint32_t kNodeLeft = 0x08;
constexpr uint32_t kNodeNext = 0x0C;
constexpr uint32_t kNodeRight = 0x10;

// The names of the set flags of a CFlags tree that start with `prefix` (CFlags_WriteSet's walk).
void collect(uintptr_t node, const char* prefix, std::vector<std::string>& out, int depth) {
    while (node && depth < 4096) {
        if (uintptr_t left = read<uintptr_t>(node + kNodeLeft)) {
            collect(left, prefix, out, depth + 1);
        }
        uintptr_t entry = read<uintptr_t>(node);
        if (entry && read<uint8_t>(entry + kFlagSet)) {
            std::string name = GameString::copy(entry);
            if (name.compare(0, std::strlen(prefix), prefix) == 0) {
                out.push_back(name);
            }
        }
        if (uintptr_t right = read<uintptr_t>(node + kNodeRight)) {
            collect(right, prefix, out, depth + 1);
        }
        node = read<uintptr_t>(node + kNodeNext);
        ++depth;
    }
}

// Runs set_country_flag's or clr_country_flag's Execute for the flag `name` in `scope`'s country, on an
// object with only the name filled in (all they read besides the scope). The slot is read as it is now:
// another plugin may have replaced it after we were installed.
void run_flag_effect(uint32_t vtable, const std::string& name, uintptr_t scope, int arg) {
    alignas(4) uint8_t effect[kEffectBytes] = {};
    GameString game_name(name);
    std::memcpy(effect + kEffectName, &game_name, sizeof(game_name));
    using ExecuteFn = void(__fastcall*)(uintptr_t, void*, uintptr_t, int);
    auto execute = read<ExecuteFn>(hooks::exe_va(vtable) + kEffectSlotExecute * 4);
    execute(reinterpret_cast<uintptr_t>(effect), nullptr, scope, arg);
}

}  // namespace

std::vector<std::string> flags_with_prefix(uintptr_t country, const char* prefix) {
    std::vector<std::string> names;
    collect(flags_root(country), prefix, names, 0);
    return names;
}

uintptr_t flags_root(uintptr_t country) { return read<uintptr_t>(country + kCountryFlags + kFlagsRoot); }

void choose_flag(uintptr_t scope, int arg, const char* prefix, const std::string& flag) {
    uintptr_t owner = country(read<int>(scope + kScopeCountryIndex));
    for (const std::string& name : flags_with_prefix(owner, prefix)) {
        if (name != flag) {
            run_flag_effect(kClrCountryFlagVtable, name, scope, arg);
        }
    }
    if (!flag.empty()) {
        run_flag_effect(kSetCountryFlagVtable, flag, scope, arg);
    }
}

void set_country_flag(int index, const std::string& flag, bool on) {
    // All the two effects read of their scope is its country (0x008829E0, 0x00882A40).
    alignas(4) uint8_t scope[kEventScopeSize] = {};
    uint32_t tag = read<uint32_t>(country(index) + kCountryTag);
    std::memcpy(scope + kScopeCountryTag, &tag, sizeof(tag));
    std::memcpy(scope + kScopeCountryIndex, &index, sizeof(index));
    run_flag_effect(on ? kSetCountryFlagVtable : kClrCountryFlagVtable, flag,
                    reinterpret_cast<uintptr_t>(scope), 0);
}

void construct_string(uintptr_t out, const std::string& text) {
    std::memset(reinterpret_cast<void*>(out), 0, sizeof(GameString));
    *reinterpret_cast<uint32_t*>(out + 0x14) = 15;
    using AssignFn = void(__fastcall*)(uintptr_t, void*, const char*, size_t);
    reinterpret_cast<AssignFn>(hooks::exe_va(kStringAssign))(out, nullptr, text.c_str(), text.size());
}

}  // namespace se::game
