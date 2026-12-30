# script_extender: the Victoria II Script Extender, a plugin for The Grand Loader. It has
# its own zip, which needs the loader installed.
project(script_extender LANGUAGES CXX)

add_library(script_extender SHARED
    src/main.cpp
    src/config.cpp
    src/features/building_map_mode.cpp
    src/features/change_country_name.cpp
    src/features/change_flag.cpp
    src/features/buildings_ai.cpp
    src/features/claimed_land.cpp
    src/features/colonial_map_color.cpp
    src/features/country_upgrade.cpp
    src/features/demand_province.cpp
    src/features/direct_immigration.cpp
    src/features/empty_non_sea_adjacent.cpp
    src/features/event_background.cpp
    src/features/event_goto_province.cpp
    src/features/event_minor.cpp
    src/features/immigration/arrows.cpp
    src/features/immigration/choices.cpp
    src/features/immigration/cost.cpp
    src/features/immigration/gui_file.cpp
    src/features/immigration/gui_insert.cpp
    src/features/immigration/options.cpp
    src/features/immigration/simulation.cpp
    src/features/immigration/window.cpp
    src/features/income_modifiers.cpp
    src/features/loaded_flag.cpp
    src/features/province_flags.cpp
    src/features/total_and_vassal_ports.cpp
    src/features/treaty.cpp
    src/features/treaty/action.cpp
    src/features/treaty/api.cpp
    src/features/treaty/dismantle.cpp
    src/features/treaty/goals.cpp
    src/features/treaty/helpers.cpp
    src/features/treaty/keywords.cpp
    src/features/treaty/lists.cpp
    src/features/treaty/rules.cpp
    src/features/treaty/score.cpp
    src/features/treaty_ai_dismantle.cpp
    src/features/treaty_ui.cpp
    src/features/treaty_ui/button.cpp
    src/features/treaty_ui/dialogs.cpp
    src/features/treaty_ui/editor.cpp
    src/features/treaty_ui/loading.cpp
    src/features/treaty_ui/options.cpp
    src/features/treaty_ui/view.cpp
    src/features/vassal_map_color.cpp
    src/game/buildings.cpp
    src/game/choice_effect.cpp
    src/game/command.cpp
    src/game/console.cpp
    src/game/country_choice.cpp
    src/game/effects.cpp
    src/game/event_hooks.cpp
    src/game/game_loaded.cpp
    src/game/gui.cpp
    src/game/localisation.cpp
    src/game/script.cpp
    src/game/script_text.cpp
    src/game/text_fit.cpp
    src/game/map.cpp
    src/game/physfs.cpp
    src/game/plugin_interface.cpp
    src/game/triggers.cpp
)

target_include_directories(script_extender PRIVATE src)
target_link_libraries(script_extender PRIVATE tgl::support)
# On the one file that logs it: the commit in it changes often, and the rest need not be rebuilt for that.
set_source_files_properties(src/main.cpp PROPERTIES COMPILE_DEFINITIONS "SCRIPT_EXTENDER_VERSION=\"${TGL_VERSION_LABEL}\"")
set_target_properties(script_extender PROPERTIES PREFIX "" OUTPUT_NAME "script_extender")

# Also in the loader's zip, so the-grand-loader-<version>.zip has the loader and both plugins (EXCLUDE_FROM_ALL:
# build/ gets the files once, from the script_extender rules).
foreach(component IN ITEMS script_extender loader)
    set(exclude)
    if(component STREQUAL "loader")
        set(exclude EXCLUDE_FROM_ALL)
    endif()
    install(TARGETS script_extender RUNTIME DESTINATION mod/script_extender COMPONENT ${component} ${exclude})
    install(FILES mod/script_extender.mod DESTINATION mod COMPONENT ${component} ${exclude})
    install(FILES mod/script_extender/script_extender.ini DESTINATION mod/script_extender
            COMPONENT ${component} ${exclude})
    install(DIRECTORY mod/script_extender/localisation mod/script_extender/interface mod/script_extender/gfx
                      mod/script_extender/common
            DESTINATION mod/script_extender
            COMPONENT ${component} ${exclude})
endforeach()
# The submods the player ticks in the launcher: <name>.mod and <name>/, laid out as in mod/. They have their own zip.
install(DIRECTORY submods/ DESTINATION mod COMPONENT other_mods)
