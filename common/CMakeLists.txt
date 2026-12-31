# What the plugins of this repository share: the log line, the patch/hook primitives, the thunk register
# save, the ini reader and the .mod files of the command line. A static library, so each DLL has its own copy of the state (exe base, host).
# Not part of the plugin ABI (launcher/include/tgl/plugin_api.h) nor of the SDK package.
add_library(tgl_support STATIC
    src/ini.cpp
    src/log.cpp
    src/memory.cpp
    src/cpu_info.cpp
    src/mod_files.cpp
    src/physfs.cpp
    src/picture_sprite.cpp
    src/submods.cpp
)
target_include_directories(tgl_support PUBLIC include)
target_link_libraries(tgl_support PUBLIC tgl_plugin_api)
add_library(tgl::support ALIAS tgl_support)
