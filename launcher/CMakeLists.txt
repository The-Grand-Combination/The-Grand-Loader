# The Grand Loader (dinput8.dll proxy) and the plugin ABI it owns. Released on its own: any plugin, not
# only the Performance Patch, is loaded by it. Bump TGL_PLUGIN_API_VERSION in include/tgl/plugin_api.h
# only when the ABI changes.
project(the_grand_loader LANGUAGES CXX)

# Header-only view of the plugin ABI for plugins to consume (always available, also when the loader
# itself is not built).
add_library(tgl_plugin_api INTERFACE)
target_include_directories(tgl_plugin_api INTERFACE include)
add_library(tgl::plugin_api ALIAS tgl_plugin_api)

# SDK package: the header and the plugin guide, for authors of other plugins. Not part of the game
# layout in build/.
install(FILES include/tgl/plugin_api.h DESTINATION include/tgl COMPONENT sdk EXCLUDE_FROM_ALL)
install(FILES PLUGINS.md DESTINATION . COMPONENT sdk EXCLUDE_FROM_ALL)

if(NOT TGL_BUILD_LOADER)
    return()
endif()

add_library(dinput8 SHARED
    src/dllmain.cpp
    src/proxy.cpp
    src/loader.cpp
    src/log.cpp
    src/modlist.cpp
    src/version_label.cpp
    ../common/src/mod_files.cpp  # not tgl::support: its log goes through a plugin's host
    dinput8.def
)

target_include_directories(dinput8 PRIVATE ../common/include)
target_link_libraries(dinput8 PRIVATE tgl::plugin_api)
# On the one file that logs it: the commit in it changes often, and the rest need not be rebuilt for that.
set_source_files_properties(src/loader.cpp PROPERTIES COMPILE_DEFINITIONS "TGL_VERSION=\"${TGL_VERSION_LABEL}\"")
set_target_properties(dinput8 PROPERTIES PREFIX "" OUTPUT_NAME "dinput8")

install(TARGETS dinput8 RUNTIME DESTINATION . COMPONENT loader)
# The loader's own readme goes into its release zip only, not into the game layout in build/.
install(FILES README.md DESTINATION . RENAME the-grand-loader-README.md COMPONENT loader EXCLUDE_FROM_ALL)
