#include <windows.h>

#include "tgl/plugin_api.h"

#include "config.h"
#include "features/building_map_mode.h"
#include "features/buildings_ai.h"
#include "features/change_country_name.h"
#include "features/change_flag.h"
#include "features/claimed_land.h"
#include "features/colonial_map_color.h"
#include "features/country_upgrade.h"
#include "features/demand_province.h"
#include "features/direct_immigration.h"
#include "features/empty_non_sea_adjacent.h"
#include "features/event_background.h"
#include "features/event_goto_province.h"
#include "features/event_minor.h"
#include "features/income_modifiers.h"
#include "features/loaded_flag.h"
#include "features/province_flags.h"
#include "features/total_and_vassal_ports.h"
#include "features/treaty.h"
#include "features/vassal_map_color.h"
#include "hooks/memory.h"
#include "log.h"

extern "C" __declspec(dllexport) int TGL_PluginInit(const TGL_HostApi* host) {
    if (!host || host->api_version != TGL_PLUGIN_API_VERSION || host->struct_size < sizeof(TGL_HostApi)) {
        return 1;
    }
    tgl::set_host(host);
    if (host->exe_size < se::hooks::kListingImageSize) {
        se::logf("v2game.exe is not the 3.04 one (image of 0x%X bytes); nothing is patched", host->exe_size);
        return 1;
    }
    se::hooks::set_exe_base(host->exe_base);
    se::logf("Victoria II Script Extender %s", SCRIPT_EXTENDER_VERSION);

    se::Config config = se::load_config(host->config_file);
    se::features::install_building_map_mode(config);
    se::features::install_buildings_ai(config);
    se::features::install_country_upgrade(config);
    se::features::install_demand_province(config);
    // demand_province, change_flag, change_country_name, total_and_vassal_num_of_ports,
    // has_empty_non_sea_adjacent_province and treaty chain onto the same CALL CBManager_Load (0x0063DCD2), and
    // treaty onto demand_province's OnKeyword slot: demand_province before treaty.
    se::features::install_change_flag(config);
    se::features::install_change_country_name(config);
    se::features::install_total_and_vassal_ports(config);
    se::features::install_direct_immigration(config);
    se::features::install_empty_non_sea_adjacent(config);
    se::features::install_event_background(config);
    se::features::install_event_goto_province(config);
    se::features::install_event_minor(config);
    se::features::install_income_modifiers(config);
    se::features::install_loaded_flag();  // no ini key: always on
    se::features::install_province_flags(config);
    se::features::install_treaty(config);
    se::features::install_vassal_map_color(config);
    se::features::install_claimed_land(config);
    // chains onto two of the calls vassal_map_color redirects: after it, to shade the vassal's colour
    se::features::install_colonial_map_color(config);
    tgl::log_off_summary();
    return 0;
}
