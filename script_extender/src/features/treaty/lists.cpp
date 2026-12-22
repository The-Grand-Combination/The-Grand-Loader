#include "features/treaty/internal.h"

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include "game/localisation.h"
#include "game/map.h"
#include "log.h"

// common/se_partitions.txt and common/ai_interests.txt: land by country tag.

namespace se::features::treaty_impl {

namespace {

// stdcall (province, CountryRef*, bool history), as add_core
constexpr uint32_t kProvinceAddCore = 0x004B61A0;
constexpr const wchar_t* kPartitionsFile = L"common\\se_partitions.txt";
constexpr const wchar_t* kInterestsFile = L"common\\ai_interests.txt";

std::wstring widen(const std::string& s) { return std::wstring(s.begin(), s.end()); }

bool is_number(const std::string& word) {
    return !word.empty() &&
           std::all_of(word.begin(), word.end(), [](char c) { return c >= '0' && c <= '9'; });
}

// The tag's three letters as a country's +0x1C holds them.
uint32_t pack_tag(const std::string& tag) {
    uint32_t packed = 0;
    std::memcpy(&packed, tag.c_str(), 3);
    return packed;
}

std::once_flag g_partitions_once;

using Partitions = std::map<uint32_t, std::vector<uint32_t>>;

Partitions& g_partitions() {
    static Partitions v;
    return v;
}  // tag -> its provinces, sorted (load_partitions)

// A file of `TAG = { REGION ... provinces = { id ... } }` blocks (the mod's, else the plugin's) into
// tag -> sorted province ids. Regions are those of map/region.txt.
void load_tag_lists(const wchar_t* file, Partitions& out, const char* what) {
    std::wstring path = game::game_file(file);
    if (path.empty()) {
        path = std::wstring(host().plugin_dir) + L"\\" + file;
    }
    std::vector<std::string> words = script_words(read_file(path));
    if (words.empty()) {
        logf("treaty: no %ls; no %s", file, what);
        return;
    }
    // map/region.txt: `REGION = { id ... }`
    std::map<std::string, std::vector<uint32_t>> regions;
    std::vector<std::string> region_words = script_words(read_file(game::game_file(L"map\\region.txt")));
    for (size_t i = 0; i + 2 < region_words.size(); ++i) {
        if (region_words[i + 1] != "=" || region_words[i + 2] != "{") {
            continue;
        }
        std::vector<uint32_t>& ids = regions[region_words[i]];
        for (i += 3; i < region_words.size() && region_words[i] != "}"; ++i) {
            if (is_number(region_words[i])) {
                ids.push_back(static_cast<uint32_t>(std::strtoul(region_words[i].c_str(), nullptr, 10)));
            }
        }
    }
    // `TAG = { REGION ... provinces = { id ... } }`
    for (size_t i = 0; i + 2 < words.size(); ++i) {
        if (words[i].size() != 3 || words[i + 1] != "=" || words[i + 2] != "{") {
            logf("treaty: %ls: unexpected '%s'", file, words[i].c_str());
            continue;
        }
        std::vector<uint32_t>& ids = out[pack_tag(words[i])];
        int depth = 1;
        bool listing = false;  // inside provinces = { }
        for (i += 3; i < words.size() && depth > 0; ++i) {
            const std::string& w = words[i];
            if (w == "{") {
                ++depth;
            } else if (w == "}") {
                --depth;
                listing = false;
            } else if (w == "provinces") {
                listing = true;
            } else if (is_number(w)) {
                ids.push_back(static_cast<uint32_t>(std::strtoul(w.c_str(), nullptr, 10)));
            } else if (w != "=" && !listing) {
                auto it = regions.find(w);
                if (it == regions.end()) {
                    logf("treaty: %ls: no region %s", file, w.c_str());
                } else {
                    ids.insert(ids.end(), it->second.begin(), it->second.end());
                }
            }
        }
        --i;  // the loop's ++i
        std::sort(ids.begin(), ids.end());
        ids.erase(std::unique(ids.begin(), ids.end()), ids.end());
    }
    logf("treaty: %u %s from %ls", static_cast<unsigned>(out.size()), what, path.c_str());
}

void load_partitions() { load_tag_lists(kPartitionsFile, g_partitions(), "partitions"); }

// common/ai_interests.txt: the land a country wants (same format). An AI dismantler takes it, or gives an
// ally its, before colonies and other land (treaty_dismantle_ai_interest).
std::once_flag g_interests_once;

Partitions& g_interests() { static Partitions v; return v; }

const std::vector<uint32_t>* interests_of(int country) {
    std::call_once(g_interests_once, [] { load_tag_lists(kInterestsFile, g_interests(), "interest lists"); });
    uintptr_t c = country > 0 ? game::country(country) : 0;
    if (!c) {
        return nullptr;
    }
    auto it = g_interests().find(read<uint32_t>(c + game::kCountryTag) & 0xFFFFFF);
    return it == g_interests().end() || it->second.empty() ? nullptr : &it->second;
}

// The provinces of the country's partition, or null when it has none.
const std::vector<uint32_t>* partition_of(int country) {
    std::call_once(g_partitions_once, load_partitions);
    uintptr_t c = game::country(country);
    if (!c) {
        return nullptr;
    }
    auto it = g_partitions().find(read<uint32_t>(c + game::kCountryTag) & 0xFFFFFF);
    return it == g_partitions().end() || it->second.empty() ? nullptr : &it->second;
}

bool in_partition(const std::vector<uint32_t>& ids, uint32_t province) {
    return std::binary_search(ids.begin(), ids.end(), province);
}

}  // namespace

// --- Partitions ----------------------------------------------------------------------------------
// common/se_partitions.txt (the -mod= folders', else the plugin's): which country a loser can be broken
// into, whoever holds the land now. `TAG = { REGION ... provinces = { id ... } }`, regions of map/region.txt.
// A po_partition CB lists the tags with land of theirs held by the giver, then the giver's states holding
// some; the term is a po_transfer_provinces one (the whole state goes) and its listed provinces become
// the tag's cores.

// A treaty CB with `po_partition = yes`.
bool is_partition_cb(uintptr_t cb) {
    return std::find(g_partition_cbs().begin(), g_partition_cbs().end(), cb) != g_partition_cbs().end();
}

bool province_of_interest(uint32_t province, int country) {
    const std::vector<uint32_t>* ids = interests_of(country);
    return ids && std::binary_search(ids->begin(), ids->end(), province);
}

// One of `states` holds a province of `country`'s interest.
bool of_interest(const std::vector<uintptr_t>& states, int country) {
    const std::vector<uint32_t>* ids = interests_of(country);
    if (!ids) {
        return false;
    }
    for (uintptr_t state : states) {
        uintptr_t end = read<uintptr_t>(state + game::kStateProvinceIds + 4);
        for (uintptr_t p = read<uintptr_t>(state + game::kStateProvinceIds); p < end; p += 4) {
            if (std::binary_search(ids->begin(), ids->end(), read<uint32_t>(p))) {
                return true;
            }
        }
    }
    return false;
}

// The giver holds land of `third`'s partition, and `third` is no great power (the table holds every core
// of the mod, homelands of the great powers too: land for them is a cession, not a partition).
bool partition_allows(int gains, int gives, int third) {
    const std::vector<uint32_t>* ids = partition_of(third);
    if (!ids || third == gains || third == gives ||
        read<uint8_t>(game::country(third) + game::kCountryGreatPower)) {
        return false;
    }
    uintptr_t giver = game::country(gives);
    for (const int* p = read<const int*>(giver + game::kCountryProvinces);
         p < read<const int*>(giver + game::kCountryProvinces + 4); ++p) {
        if (in_partition(*ids, static_cast<uint32_t>(*p))) {
            return true;
        }
    }
    return false;
}

// The state holding `province` has a province of `third`'s partition.
bool state_in_partition(uint32_t province, int third) {
    const std::vector<uint32_t>* ids = partition_of(third);
    uintptr_t state = province ? read<uintptr_t>(game::province(province) + game::kProvinceState) : 0;
    if (!ids || !state) {
        return false;
    }
    for (const uint32_t* p = read<const uint32_t*>(state + game::kStateProvinceIds);
         p < read<const uint32_t*>(state + game::kStateProvinceIds + 4); ++p) {
        if (in_partition(*ids, *p)) {
            return true;
        }
    }
    return false;
}

// Before a partition term runs: the provinces of the third country's partition in the state it takes
// become its cores (Province_AddCore, as add_core), so the country is released or grows with them.
void add_partition_cores(uintptr_t g) {
    int third = read<int>(g + kGoalThirdIndex);
    const std::vector<uint32_t>* ids = partition_of(third);
    uintptr_t state =
        read<uintptr_t>(game::province(read<uint32_t>(g + kGoalProvince)) + game::kProvinceState);
    if (!ids || !state) {
        return;
    }
    uint32_t ref[2] = {read<uint32_t>(game::country(third) + game::kCountryTag),
                       static_cast<uint32_t>(third)};
    uint32_t* ref_ptr = ref;
    uintptr_t add_core = hooks::exe_va(kProvinceAddCore);
    std::vector<uint32_t> ids_in_state;
    for (const uint32_t* p = read<const uint32_t*>(state + game::kStateProvinceIds);
         p < read<const uint32_t*>(state + game::kStateProvinceIds + 4); ++p) {
        if (in_partition(*ids, *p)) {
            ids_in_state.push_back(*p);
        }
    }
    for (uint32_t id : ids_in_state) {
        uintptr_t province = game::province(id);
        __asm {
            mov esi, esp
            push 1
            push ref_ptr
            push province
            call add_core
            mov esp, esi
        }
    }
    *reinterpret_cast<uint8_t*>(game::country(third) + game::kCountryCoresChanged) = 1;
}

}  // namespace se::features::treaty_impl
