#include "features/treaty/internal.h"

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <iterator>
#include <map>
#include <string>

#include "game/localisation.h"

// Reading and writing the game objects a treaty is made of, and its texts.

namespace se::features::treaty_impl {

namespace {

// CDiplomaticAction / CPeaceAction fields
constexpr uint32_t kActorTag = 0x08;

bool is_treaty(uintptr_t action) { return action && read<uintptr_t>(action) == g_vtable; }

// --- Texts ---------------------------------------------------------------------------------------

const char* const kTextKeys[] = {
    "SE_TREATY_TITLE",       "SE_TREATY_OFFER",      "SE_TREATY_MONEY_ACTOR",    "SE_TREATY_MONEY_RECIPIENT",
    "SE_TREATY_NO_TERMS",    "SE_TREATY_AT_WAR",     "SE_TREATY_GONE",           "SE_TREATY_TERM_INVALID",
    "SE_TREATY_TERM_ANNEX",  "SE_TREATY_TERM_OWNER", "SE_TREATY_TERM_OCCUPIED",  "SE_TREATY_TERM_LAST_STATE",
    "SE_TREATY_MONEY_SHORT", "SE_TREATY_TERM_SIDES", "SE_TREATY_TERM_DUPLICATE",
};

// The texts of kTextKeys, read once on first use (from a hook, never under the loader lock).
const std::map<std::string, std::string>& texts() {
    static const std::map<std::string, std::string> table =
        game::read_localisation({std::begin(kTextKeys), std::end(kTextKeys)});
    return table;
}

}  // namespace

// A game std::string at `out` (uninitialised memory) holding `text`; the game frees it.
void make_game_string(uintptr_t out, const std::string& text) {
    std::memset(reinterpret_cast<void*>(out), 0, 0x1C);
    *reinterpret_cast<uint32_t*>(out + 0x14) = 15;
    using AssignFn = void(__fastcall*)(uintptr_t, void*, const char*, size_t);
    fn<AssignFn>(game::kStringAssign)(out, nullptr, text.c_str(), text.size());
}

// Copies and frees a game std::string the game wrote into `at`.
std::string take_game_string(uintptr_t at) {
    std::string text = GameString::copy(at);
    if (read<uint32_t>(at + 0x14) > 15) {
        game_delete(read<void*>(at));
    }
    return text;
}

bool is_treaty_cb(uintptr_t cb) {
    for (uintptr_t c : g_cbs()) {
        if (c == cb) {
            return true;
        }
    }
    return false;
}

uintptr_t relation(int a, int b) {
    return read<uintptr_t>(read<uintptr_t>(game::country(a) + game::kCountryRelations) +
                           static_cast<uint32_t>(b) * 4);
}

bool exists(int country) {
    uintptr_t c = game::country(country);
    return c &&
           read<uintptr_t>(c + game::kCountryProvinces) != read<uintptr_t>(c + game::kCountryProvinces + 4);
}

bool is_human(int country) {
    uintptr_t humans = game::world() + game::kWorldHumans;
    auto begin = read<const int*>(humans);
    auto end = read<const int*>(humans + 4);
    return country >= 0 && country < end - begin && begin[country] != 0;
}

// The English text of `key` (mod/script_extender/localisation), or the key itself when it is missing or
// empty. For display and the log only: nothing on the lockstep path compares texts (the problem functions
// below return keys), so a localisation file cannot change what a treaty does.
std::string text(const char* key) {
    auto it = texts().find(key);
    return it == texts().end() || it->second.empty() ? std::string(key) : it->second;
}

std::string replace(std::string s, const std::string& token, const std::string& value) {
    for (size_t at = s.find(token); at != std::string::npos; at = s.find(token, at + value.size())) {
        s.replace(at, token.size(), value);
    }
    return s;
}

std::string pounds(int64_t fixed) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "%lld", static_cast<long long>(fixed / kMoneyOne));
    return buf;
}

Vec vec(uintptr_t at) { return {read<uintptr_t>(at), read<uintptr_t>(at + 4), read<uintptr_t>(at + 8)}; }

size_t goal_count(uintptr_t action) {
    Vec goals = vec(action + kGoals);
    return (goals.end - goals.begin) / kWarGoalSize;
}

uintptr_t goal(uintptr_t action, size_t i) { return vec(action + kGoals).begin + i * kWarGoalSize; }

bool selected(uintptr_t action, size_t i) {
    Vec flags = vec(action + kFlags);
    return i < (flags.end - flags.begin) / 4 && read<int>(flags.begin + i * 4) != 0;
}

// Replaces a game vector's storage with `count` elements of `size` bytes copied from `data`.
void set_vector(uintptr_t at, const void* data, size_t count, size_t size) {
    Vec old = vec(at);
    void* storage = count ? game_new(count * size) : nullptr;
    if (count && !storage) {
        return;  // out of game memory: the vector keeps what it had
    }
    if (count) {
        std::memcpy(storage, data, count * size);
    }
    auto* v = reinterpret_cast<uintptr_t*>(at);
    v[0] = reinterpret_cast<uintptr_t>(storage);
    v[1] = v[2] = v[0] + count * size;
    if (old.begin) {
        game_delete(reinterpret_cast<void*>(old.begin));
    }
}

bool transfers_puppet(uintptr_t cb) {
    return std::find(g_transfer_puppet_cbs().begin(), g_transfer_puppet_cbs().end(), cb) !=
           g_transfer_puppet_cbs().end();
}

// A treaty CB with `goes_to_third = yes`: what the term takes goes to its third country, not to the gainer.
bool goes_to_third(uintptr_t cb) {
    return std::find(g_to_third_cbs().begin(), g_to_third_cbs().end(), cb) != g_to_third_cbs().end();
}

}  // namespace se::features::treaty_impl
