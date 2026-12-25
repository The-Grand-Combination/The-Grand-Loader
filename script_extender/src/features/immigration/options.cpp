#include "features/immigration/options.h"

#include <algorithm>
#include <iterator>
#include <map>

#include "features/immigration/label.h"
#include "game/localisation.h"
#include "game/objects.h"
#include "hooks/memory.h"

namespace se::features::immigration {

namespace {

using game::GameString;
using game::read;

// Frames of GFX_direct_immigration_strip (the mod's direct_immigration.gfx), 1-4: attract accepted /
// unaccepted, encourage accepted / unaccepted. The window adds what shows them chosen.
constexpr int kFrameAccepted = 1;

// Every pop type but the first entry: PopTypeDb_Load puts the engine's null type ("null_pop") at index 0.
game::Range pop_types() {
    uintptr_t db = read<uintptr_t>(hooks::exe_va(game::kPopTypeDb));
    if (!db) {
        return {nullptr, nullptr};
    }
    game::Range types = game::vector_at(db + game::kPopTypeDbTypes);
    if (types.begin < types.end) {
        ++types.begin;
    }
    return types;
}

// The cultures of the pops of `country`: the primary one, the accepted ones, then the others; each group
// by population, largest first.
std::vector<uintptr_t> cultures_of(uintptr_t country) {
    std::map<uintptr_t, int64_t> sizes;
    game::Range provinces = game::vector_at(country + game::kCountryProvinces); // of ids, 4 bytes each
    for (const uintptr_t* id = provinces.begin; id < provinces.end; ++id) {
        uintptr_t province = game::province(static_cast<uint32_t>(*id));
        if (!province) {
            continue;
        }
        uintptr_t end = read<uintptr_t>(province + game::kProvincePopLists + 4);
        for (uintptr_t list = read<uintptr_t>(province + game::kProvincePopLists); list < end; list += 16) {
            for (uintptr_t pop = read<uintptr_t>(list); pop; pop = read<uintptr_t>(pop + game::kPopNext)) {
                if (uintptr_t culture = read<uintptr_t>(pop + game::kPopCulture)) {
                    sizes[culture] += read<int>(pop + game::kPopSize);
                }
            }
        }
    }
    std::map<uintptr_t, int> ranks;
    for (uintptr_t node = read<uintptr_t>(country + game::kCountryAccepted); node;
         node = read<uintptr_t>(node + 8)) {
        ranks[read<uintptr_t>(node)] = 1;
    }
    ranks[read<uintptr_t>(country + game::kCountryPrimary)] = 2;

    struct Entry {
        uintptr_t culture;
        int rank;
        int64_t size;
        std::string name;
    };
    std::vector<Entry> entries;
    for (const auto& [culture, size] : sizes) {
        auto rank = ranks.find(culture);
        entries.push_back({culture, rank == ranks.end() ? 0 : rank->second, size,
                           GameString::copy(culture + game::kCultureName)});
    }
    std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
        if (a.rank != b.rank) {
            return a.rank > b.rank;
        }
        return a.size != b.size ? a.size > b.size : a.name < b.name;
    });
    std::vector<uintptr_t> out;
    for (const Entry& e : entries) {
        out.push_back(e.culture);
    }
    return out;
}

std::string with_name(std::string text, const std::string& name) {
    size_t at = text.find("$WHO$");
    return at == std::string::npos ? text : text.replace(at, 5, name);
}

} // namespace

std::vector<Option> options_of(int row) {
    static const char* const kKeys[2][3] = {
        {"DIRECT_IMMIGRATION_ATTRACT_ACCEPTED", "DIRECT_IMMIGRATION_ATTRACT_UNACCEPTED",
         "DIRECT_IMMIGRATION_ATTRACT"},
        {"DIRECT_IMMIGRATION_EMIGRATE_ACCEPTED", "DIRECT_IMMIGRATION_EMIGRATE_UNACCEPTED",
         "DIRECT_IMMIGRATION_EMIGRATE"}};
    game::Range types = pop_types();

    std::vector<std::string> keys;
    for (const auto& action : kKeys) {
        keys.insert(keys.end(), std::begin(action), std::end(action));
    }
    for (const uintptr_t* type = types.begin; type < types.end; ++type) {
        keys.push_back(GameString::copy(*type + game::kPopTypeName));
    }
    std::map<std::string, std::string> texts = game::read_localisation(keys);
    auto text = [&](const std::string& key) {
        auto it = texts.find(key);
        return it == texts.end() ? key : it->second;
    };

    int a = row % 2;
    Action action = a == 0 ? Action::kAttract : Action::kEmigrate;
    std::string of_group = text(kKeys[a][2]);
    std::vector<Option> options;
    if (row >= 2) {
        for (const uintptr_t* type = types.begin; type < types.end; ++type) {
            std::string script_name = GameString::copy(*type + game::kPopTypeName);
            std::string name = text(script_name);
            int sprite = std::max(read<int>(*type + game::kPopTypeSprite), 1);
            options.push_back({action, Target::kPopType, *type, script_name, with_name(of_group, name),
                               search_form(name), "", sprite});
        }
        return options;
    }
    options.push_back({action, Target::kAccepted, 0, "", text(kKeys[a][0]), "", "", kFrameAccepted + a * 2});
    options.push_back(
        {action, Target::kUnaccepted, 0, "", text(kKeys[a][1]), "", "", kFrameAccepted + a * 2 + 1});
    for (uintptr_t culture : cultures_of(game::country(game::player_index()))) {
        std::string name = GameString::copy(culture + game::kCultureText);
        options.push_back({action, Target::kCulture, culture, GameString::copy(culture + game::kCultureName),
                           with_name(of_group, name), search_form(name), culture_label(name), 0});
    }
    return options;
}

} // namespace se::features::immigration
