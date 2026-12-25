#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <iterator>
#include <map>
#include <string>
#include <vector>

#include "features/treaty_ui/internal.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"
#include "log.h"

// What the treaty editor offers, and the names it shows.

namespace se::features::treaty_ui {

namespace {

using game::fn;
using game::GameString;
using game::read;
using game::vt;

constexpr uint32_t kStateGetName = 0x004CECE0; // CState vt[0x20]: thiscall (std::string* out) -> out
constexpr uint32_t kStringDtor = 0x00408AD0;   // std_string_dtor, fastcall (std::string*)

const char* const kUiKeys[] = {
    "SE_TREATY_TITLE",
    "SE_TREATY_TERMS",
    "SE_TREATY_MODE_DEMAND",
    "SE_TREATY_MODE_GIVE",
    "SE_TREATY_PICK_CB_DEMAND",
    "SE_TREATY_PICK_CB_OFFER",
    "SE_TREATY_PICK_PROVINCE",
    "SE_TREATY_NO_OPTIONS",
    "SE_TREATY_BACK",
    "SE_TREATY_MONEY",
    "SE_TREATY_PICK_MONEY",
    "SE_TREATY_SCORE",
    "SE_TREATY_MONEY_TREASURY",
    "SE_TREATY_WILL_ACCEPT",
    "SE_TREATY_WILL_NOT_ACCEPT",
    "SE_TREATY_SEND",
    "SE_TREATY_CANCEL",
    "SE_TREATY_TERM_GAIN",
    "SE_TREATY_TERM_GIVE",
    "SE_TREATY_PICK_COUNTRY",
    "SE_TREATY_DISMANTLE_TITLE",
    "SE_TREATY_DISMANTLE_POINTS",
    "SE_TREATY_DISMANTLE_INFAMY",
    "SE_TREATY_DISMANTLE_FORCED",
    "SE_TREATY_IMPOSE",
    "SE_TREATY_NOTICE_TITLE",
    "SE_TREATY_NOTICE",
    "SE_TREATY_OK",
};

std::string name_of(const Editor& e, const std::string& key) {
    auto it = e.texts.find(key);
    return it == e.texts.end() ? key : it->second;
}

std::string province_name(const Editor& e, uint32_t id) {
    char key[16];
    std::snprintf(key, sizeof(key), "PROV%u", id);
    return name_of(e, key);
}

// The name of the province's state, as the war goal dialog shows it (CState_GetName).
std::string state_name(uint32_t province) {
    uintptr_t state = read<uintptr_t>(game::province(province) + game::kProvinceState);
    if (!state) {
        return {};
    }
    alignas(4) uint8_t out[sizeof(GameString)];
    using NameFn = void*(__thiscall*)(uintptr_t, void*);
    fn<NameFn>(kStateGetName)(state, out);
    std::string name = GameString::copy(reinterpret_cast<uintptr_t>(out));
    fn<void(__fastcall*)(void*)>(kStringDtor)(out);
    return name;
}

// The places of the giver a term of `cb` can name: one province per state, or every province for a
// po_demand_province CB.
std::vector<uint32_t> giver_places(const Editor& e, uintptr_t cb) {
    std::vector<uint32_t> places;
    std::vector<uintptr_t> states;
    bool per_state = !takes_one_province(cb);
    uintptr_t giver = game::country(e.gives());
    for (const int* p = read<const int*>(giver + game::kCountryProvinces);
         p < read<const int*>(giver + game::kCountryProvinces + 4); ++p) {
        uintptr_t state = read<uintptr_t>(game::province(static_cast<uint32_t>(*p)) + game::kProvinceState);
        if (per_state && std::find(states.begin(), states.end(), state) != states.end()) {
            continue;
        }
        states.push_back(state);
        places.push_back(static_cast<uint32_t>(*p));
    }
    return places;
}

// Whether a term of `cb` could be added now: some third country and place it needs that pass. Stops at
// the first.
bool cb_has_options(const Editor& e, uintptr_t cb) {
    if (!treaty::cb_usable(cb, e.gains(), e.gives())) {
        return false;
    }
    std::vector<int> thirds{0};
    if (treaty::cb_needs_country(cb)) {
        thirds.clear();
        int count = game::country_count();
        for (int c = 1; c < count; ++c) {
            if (c != e.me && c != e.them && treaty::country_allowed(cb, e.gains(), e.gives(), c)) {
                thirds.push_back(c);
            }
        }
    }
    std::vector<uint32_t> places{0};
    if (treaty::cb_needs_province(cb)) {
        places = giver_places(e, cb);
    }
    for (int third : thirds) {
        for (uint32_t place : places) {
            if (treaty::check_term(e.action, {cb, e.gains(), e.gives(), place, third}).empty()) {
                return true;
            }
        }
    }
    return false;
}

} // namespace

// Names shown in the editor: our texts, the treaty CBs, the countries and the provinces.
std::map<std::string, std::string> editor_texts() {
    std::vector<std::string> keys(std::begin(kUiKeys), std::end(kUiKeys));
    for (uintptr_t cb : treaty::treaty_cbs()) {
        keys.push_back(GameString::copy(cb + game::kCbName));
    }
    int country_count = game::country_count();
    for (int c = 1; c < country_count; ++c) {
        uint32_t tag = read<uint32_t>(game::country(c) + game::kCountryTag);
        keys.emplace_back(reinterpret_cast<const char*>(&tag), 3);
    }
    // Every province, not only the two countries': the first editor reads the files, the others do not.
    size_t province_count = game::vector_at(game::world() + game::kWorldProvinces).size();
    for (size_t id = 1; id < province_count; ++id) {
        keys.push_back("PROV" + std::to_string(id));
    }
    return game::read_localisation(keys);
}

std::string cb_name(const Editor& e, uintptr_t cb) {
    return name_of(e, GameString::copy(cb + game::kCbName));
}

std::string place_name(const Editor& e, uintptr_t cb, uint32_t province) {
    return takes_one_province(cb) ? province_name(e, province) : state_name(province);
}

std::string country_name(const Editor& e, int index) {
    uint32_t tag = read<uint32_t>(game::country(index) + game::kCountryTag);
    return name_of(e, std::string(reinterpret_cast<const char*>(&tag), 3));
}

void compute_options(Editor& e) {
    e.cb_options.clear();
    e.cb_enabled.clear();
    e.province_options.clear();
    e.country_options.clear();
    if (e.budget < 0) {
        return; // a notice: nothing to pick
    }
    if (!e.picked_cb) {
        // Every treaty CB is listed; one with nothing to take now is grey.
        e.cb_options.push_back(kMoneyOption);
        e.cb_enabled.push_back(true);
        for (uintptr_t cb : treaty::treaty_cbs()) {
            if (treaty::cb_unsupported(cb) || (e.budget && !treaty::is_dismantling(cb))) {
                continue; // a forced treaty lists only the is_dismantling_cb ones
            }
            e.cb_options.push_back(cb);
            e.cb_enabled.push_back(cb_has_options(e, cb));
        }
        return;
    }
    if (e.picked_cb == kMoneyOption) {
        return; // typed in the edit box
    }
    if (treaty::cb_needs_country(e.picked_cb) && !e.picked_third) {
        int count = game::country_count();
        int allowed = 0;
        std::string first_problem;
        for (int c = 1; c < count; ++c) {
            if (c == e.me || c == e.them) {
                continue;
            }
            if (!treaty::country_allowed(e.picked_cb, e.gains(), e.gives(), c)) {
                continue;
            }
            ++allowed;
            // Listed only with something left to take: a place that passes, when the CB needs one (the
            // states already in the treaty no longer do).
            std::string why = treaty::check_term(e.action, {e.picked_cb, e.gains(), e.gives(), 0, c});
            if (treaty::cb_needs_province(e.picked_cb)) {
                for (uint32_t place : giver_places(e, e.picked_cb)) {
                    why = treaty::check_term(e.action, {e.picked_cb, e.gains(), e.gives(), place, c});
                    if (why.empty()) {
                        break;
                    }
                }
            }
            if (why.empty()) {
                e.country_options.push_back(c);
            } else if (first_problem.empty()) {
                first_problem = why;
            }
        }
        if (g_log) {
            logf("treaty: %s, %d gains from %d: %d of %d countries pass allowed_countries, %u usable%s%s",
                 GameString::copy(e.picked_cb + game::kCbName).c_str(), e.gains(), e.gives(), allowed,
                 count - 1, static_cast<unsigned>(e.country_options.size()),
                 first_problem.empty() ? "" : "; first refusal: ", first_problem.c_str());
        }
        return;
    }
    if (!treaty::cb_needs_province(e.picked_cb)) {
        return;
    }
    uintptr_t giver = game::country(e.gives());
    auto begin = read<const int*>(giver + game::kCountryProvinces);
    auto end = read<const int*>(giver + game::kCountryProvinces + 4);
    std::map<std::string, int> refusals;
    bool per_state = !takes_one_province(e.picked_cb);
    std::vector<uintptr_t> listed_states;
    for (const int* p = begin; p < end; ++p) {
        treaty::Term term{e.picked_cb, e.gains(), e.gives(), static_cast<uint32_t>(*p), e.picked_third};
        uintptr_t state = read<uintptr_t>(game::province(term.province) + game::kProvinceState);
        if (per_state &&
            std::find(listed_states.begin(), listed_states.end(), state) != listed_states.end()) {
            continue; // the term takes the whole state: one row for it
        }
        std::string why = treaty::check_term(e.action, term);
        if (why.empty()) {
            e.province_options.push_back(term.province);
            listed_states.push_back(state);
        } else {
            ++refusals[why];
        }
    }
    if (e.picked_third && g_log) {
        std::string summary;
        for (const auto& [why, n] : refusals) {
            summary += " [" + std::to_string(n) + "x " + why + "]";
        }
        logf("treaty: %s for country %d: %u of %u provinces%s",
             GameString::copy(e.picked_cb + game::kCbName).c_str(), e.picked_third,
             static_cast<unsigned>(e.province_options.size()), static_cast<unsigned>(end - begin),
             summary.c_str());
    }
}

bool choosing_country(const Editor& e) {
    return e.picked_cb && e.picked_cb != kMoneyOption && treaty::cb_needs_country(e.picked_cb) &&
           !e.picked_third;
}

size_t option_count(const Editor& e) {
    return !e.picked_cb          ? e.cb_options.size()
           : choosing_country(e) ? e.country_options.size()
                                 : e.province_options.size();
}

std::string option_name(const Editor& e, uintptr_t cb) {
    return cb == kMoneyOption ? e.t("SE_TREATY_MONEY") : cb_name(e, cb);
}

} // namespace se::features::treaty_ui
