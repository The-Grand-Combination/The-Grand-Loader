#include "config.h"

#include "tgl/support/ini.h"

#include "log.h"

namespace se {

namespace {

// Every ini key, in the order of Config. `flag` keys take 0/1, `value` keys an integer within min..max.
// Ranges: percents and point counts cannot be negative (a negative one would invert a term of the AI's
// score or a budget); what divides (money_per_point) or is a budget (the dismantle points) at least 1.
constexpr tgl::ini::Key<Config> kKeys[] = {
    {"building_map_mode", &Config::building_map_mode, nullptr},
    {"country_upgrade", &Config::country_upgrade, nullptr},
    {"buildings_ai", &Config::buildings_ai, nullptr},
    {"buildings_ai_log", &Config::buildings_ai_log, nullptr},
    {"treaty_log", &Config::treaty_log, nullptr},
    {"treaty_dismantle_log", &Config::treaty_dismantle_log, nullptr},
    {"income_modifiers", &Config::income_modifiers, nullptr},
    {"province_flags", &Config::province_flags, nullptr},
    {"has_empty_non_sea_adjacent_province", &Config::has_empty_non_sea_adjacent_province, nullptr},
    {"total_and_vassal_num_of_ports", &Config::total_and_vassal_num_of_ports, nullptr},
    {"demand_province", &Config::demand_province, nullptr},
    {"event_background", &Config::event_background, nullptr},
    {"event_goto_province", &Config::event_goto_province, nullptr},
    {"event_minor", &Config::event_minor, nullptr},
    {"event_minor_seconds", nullptr, &Config::event_minor_seconds, 1, 3600},
    {"change_flag", &Config::change_flag, nullptr},
    {"change_country_name", &Config::change_country_name, nullptr},
    {"direct_immigration", &Config::direct_immigration, nullptr},
    {"direct_immigration_admin", nullptr, &Config::direct_immigration_admin, 0, 1000},
    {"direct_immigration_log", &Config::direct_immigration_log, nullptr},
    {"vassal_map_color", &Config::vassal_map_color, nullptr},
    {"vassal_map_color_own", nullptr, &Config::vassal_map_color_own, 0, 100},
    {"claimed_land", &Config::claimed_land, nullptr},
    {"colonial_map_color", &Config::colonial_map_color, nullptr},
    {"colonial_map_color_colony", nullptr, &Config::colonial_map_color_colony, 0, 100},
    {"colonial_map_color_protectorate", nullptr, &Config::colonial_map_color_protectorate, 0, 100},
    {"colonial_map_color_claimed", nullptr, &Config::colonial_map_color_claimed, 0, 100},
    {"treaty", &Config::treaty, nullptr},
    {"treaty_infamy", &Config::treaty_infamy, nullptr},
    {"treaty_ai_reluctance", nullptr, &Config::treaty_ai_reluctance, 0},
    {"treaty_ai_give_weight", nullptr, &Config::treaty_ai_give_weight, 0},
    {"treaty_ai_money_per_point", nullptr, &Config::treaty_ai_money_per_point, 1},
    {"treaty_ai_relation", nullptr, &Config::treaty_ai_relation, 0},
    {"treaty_ai_core_gain", nullptr, &Config::treaty_ai_core_gain, 0},
    {"treaty_ai_core_give", nullptr, &Config::treaty_ai_core_give, 0},
    {"treaty_ai_power", nullptr, &Config::treaty_ai_power, 0},
    {"treaty_ai_power_cap", nullptr, &Config::treaty_ai_power_cap, 0},
    {"treaty_ai_neighbour", nullptr, &Config::treaty_ai_neighbour, 0},
    {"treaty_ai_coerce_ratio", nullptr, &Config::treaty_ai_coerce_ratio, 0},
    {"treaty_ai_hostile", nullptr, &Config::treaty_ai_hostile, 0},
    {"treaty_ai_third_party", nullptr, &Config::treaty_ai_third_party, 0},
    {"treaty_dismantle_leader", nullptr, &Config::treaty_dismantle_leader, 1},
    {"treaty_dismantle_gp", nullptr, &Config::treaty_dismantle_gp, 1},
    {"treaty_dismantle_secondary", nullptr, &Config::treaty_dismantle_secondary, 1},
    {"treaty_dismantle_other", nullptr, &Config::treaty_dismantle_other, 1},
    {"treaty_dismantle_gw", nullptr, &Config::treaty_dismantle_gw, 1},
    {"treaty_dismantle_infamy_min", nullptr, &Config::treaty_dismantle_infamy_min, 0, 1000},
    {"treaty_dismantle_infamy_max", nullptr, &Config::treaty_dismantle_infamy_max,
     0}, // >= infamy_min: check_pairs
    {"treaty_dismantle_infamy_half", nullptr, &Config::treaty_dismantle_infamy_half, 0, 100},
    {"treaty_dismantle_ai_overspend", nullptr, &Config::treaty_dismantle_ai_overspend},
    {"treaty_dismantle_ai_max_states", nullptr, &Config::treaty_dismantle_ai_max_states, 0},
    {"treaty_dismantle_ai_max_new", nullptr, &Config::treaty_dismantle_ai_max_new, 0},
    {"treaty_dismantle_ai_border", nullptr, &Config::treaty_dismantle_ai_border, 0},
    {"treaty_dismantle_ai_adjacent", nullptr, &Config::treaty_dismantle_ai_adjacent, 0},
    {"treaty_dismantle_ai_exclave", nullptr, &Config::treaty_dismantle_ai_exclave, 0},
    {"treaty_dismantle_ai_ally", nullptr, &Config::treaty_dismantle_ai_ally, 0},
    {"treaty_dismantle_ai_home_continent", nullptr, &Config::treaty_dismantle_ai_home_continent, 0},
    {"treaty_dismantle_ai_near", nullptr, &Config::treaty_dismantle_ai_near, 0},
    {"treaty_dismantle_ai_near_range", nullptr, &Config::treaty_dismantle_ai_near_range, 1},
    {"treaty_dismantle_ai_far", nullptr, &Config::treaty_dismantle_ai_far, 0},
    {"treaty_dismantle_ai_colony_repeat", nullptr, &Config::treaty_dismantle_ai_colony_repeat, 0},
    {"treaty_dismantle_ai_infamy", nullptr, &Config::treaty_dismantle_ai_infamy, 0},
    {"treaty_dismantle_ai_interest", nullptr, &Config::treaty_dismantle_ai_interest, 0},
    {"treaty_dismantle_ai_frontier", nullptr, &Config::treaty_dismantle_ai_frontier, 0},
    {"treaty_dismantle_ai_abroad", nullptr, &Config::treaty_dismantle_ai_abroad, 0},
    {"treaty_dismantle_ai_coastal_only", nullptr, nullptr, 0, 0, &Config::treaty_dismantle_ai_coastal_only},
    {"treaty_dismantle_ai_near_continents", nullptr, nullptr, 0, 0,
     &Config::treaty_dismantle_ai_near_continents},
};

// Ranges between two keys, checked once the whole file is read.
void check_pairs(Config& config) {
    if (config.treaty_dismantle_infamy_max < config.treaty_dismantle_infamy_min) {
        logf("config: treaty_dismantle_infamy_max: %d out of range, clamped to %d",
             config.treaty_dismantle_infamy_max, config.treaty_dismantle_infamy_min);
        config.treaty_dismantle_infamy_max = config.treaty_dismantle_infamy_min;
    }
}

}  // namespace

Config load_config(const std::wstring& config_file) {
    Config config;
    tgl::ini::load(config_file, kKeys, config);
    check_pairs(config);
    tgl::ini::log_config(kKeys, config);
    return config;
}

}  // namespace se
