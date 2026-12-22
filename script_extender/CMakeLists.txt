# script_extender: the Victoria II Script Extender for TGC, a plugin for The Grand Loader. Released on its
# own (it needs the loader installed); bump this version for its releases.
project(script_extender VERSION 0.1.0 LANGUAGES CXX)

add_library(script_extender SHARED
    src/main.cpp
    src/config.cpp
    src/features/building_map_mode.cpp
    src/features/change_flag.cpp
    src/features/buildings_ai.cpp
    src/features/country_upgrade.cpp
    src/features/demand_province.cpp
    src/features/event_background.cpp
    src/features/income_modifiers.cpp
    src/features/province_flags.cpp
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
    src/features/vassal_map_color.cpp
    src/game/buildings.cpp
    src/game/console.cpp
    src/game/effects.cpp
    src/game/localisation.cpp
    src/game/script.cpp
    src/game/script_text.cpp
    src/game/map.cpp
)

target_include_directories(script_extender PRIVATE src)
target_link_libraries(script_extender PRIVATE tgl::support shell32)
target_compile_definitions(script_extender PRIVATE SCRIPT_EXTENDER_VERSION="${PROJECT_VERSION}")
set_target_properties(script_extender PROPERTIES PREFIX "" OUTPUT_NAME "script_extender")

# Also in the loader's zip, so the-grand-loader-<version>.zip is the whole game drop-in (EXCLUDE_FROM_ALL:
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

set(SCRIPT_EXTENDER_VERSION "${PROJECT_VERSION}" PARENT_SCOPE)
