cmake_minimum_required(VERSION 3.25)

project(Victoria2CommunityPatches
    DESCRIPTION "The Grand Loader and its plugins for Victoria II (v2game.exe 3.04)"
    LANGUAGES CXX)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 4)
    message(FATAL_ERROR "v2game.exe is a 32-bit Windows binary: configure with an x86 toolchain (e.g. an 'x86 Native Tools' prompt).")
endif()

# One version for the loader, both plugins and the zips: build.cmd passes it on every run, and the release
# workflow gives the one typed there. Not project(VERSION): releases have used names such as 2.0.1b.
set(TGL_RELEASE_VERSION "dev" CACHE STRING "Release version, or dev for a build that is not a release")
if(NOT TGL_RELEASE_VERSION MATCHES "^(dev|[0-9]+\\.[0-9]+\\.[0-9]+[0-9A-Za-z.-]*)$")
    message(FATAL_ERROR "Version '${TGL_RELEASE_VERSION}' not understood: use e.g. 3.2.0 or 3.2.0b.")
endif()

# What the log lines say: the version and the commit it was built from, e.g. "3.2.0 (4b85e83)". Read at
# configure time, which build.cmd does on every run; only the version when there is no git.
set(TGL_VERSION_LABEL "${TGL_RELEASE_VERSION}")
find_package(Git QUIET)
if(GIT_FOUND AND EXISTS "${CMAKE_SOURCE_DIR}/.git")
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=7 HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE commit OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}" OUTPUT_VARIABLE changes OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if(commit AND changes)
        string(APPEND TGL_VERSION_LABEL " (${commit}, modified)")
    elseif(commit)
        string(APPEND TGL_VERSION_LABEL " (${commit})")
    endif()
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

if(MSVC)
    add_compile_options(/W4 /permissive- /utf-8 /Zc:__cplusplus /fp:precise)
    option(TGL_WARNINGS_AS_ERRORS "Fail the build on any warning" ON)
    if(TGL_WARNINGS_AS_ERRORS)
        add_compile_options(/WX)
    endif()
    add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)
endif()

# The loader and each plugin have their own zip, all with the same version; this tree builds them
# together, and build/ (the install prefix) is the drop-in game layout.
option(TGL_BUILD_LOADER "Build The Grand Loader (dinput8.dll)" ON)
option(BUILD_PERFORMANCE_PATCH "Build the Victoria II Performance Patch plugin" ON)
option(BUILD_SCRIPT_EXTENDER "Build the Victoria II Script Extender plugin" ON)
option(TGL_BUILD_TESTS "Build the unit tests of the code that does not need the game" ON)

add_subdirectory(launcher)  # always: it also defines the plugin ABI target (tgl::plugin_api)
add_subdirectory(common)    # tgl::support, linked into both plugins
if(BUILD_PERFORMANCE_PATCH)
    add_subdirectory(patch)
endif()
if(BUILD_SCRIPT_EXTENDER)
    add_subdirectory(script_extender)
endif()
if(TGL_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Release packages: `cpack --preset x86-release` writes one zip per component into out/release/:
#   the-grand-loader-<version>.zip             dinput8.dll + readme + both plugins below
#   the-grand-loader-other-mods-<version>.zip  the submods (mod/se_*.mod, mod/se_*/), which need the zip above
#   performance-patch-<version>.zip            mod/performance_patch.mod + mod/performance_patch/ (DLL, ini)
#   script-extender-<version>.zip              mod/script_extender.mod + mod/script_extender/
#   the-grand-loader-sdk-<version>.zip         include/tgl/plugin_api.h + PLUGINS.md
# A release has the first two; build.cmd makes only those.
set(CPACK_GENERATOR ZIP)
set(CPACK_PACKAGE_NAME "the-grand-loader")
set(CPACK_PACKAGE_VERSION "${TGL_RELEASE_VERSION}")
set(CPACK_ARCHIVE_COMPONENT_INSTALL ON)
set(CPACK_INCLUDE_TOPLEVEL_DIRECTORY OFF)  # zips extract straight into the game folder
set(CPACK_PACKAGE_DIRECTORY "${CMAKE_SOURCE_DIR}/out/release")
set(CPACK_COMPONENTS_ALL)
if(TGL_BUILD_LOADER)
    list(APPEND CPACK_COMPONENTS_ALL loader sdk)
    set(CPACK_ARCHIVE_LOADER_FILE_NAME "the-grand-loader-${TGL_RELEASE_VERSION}")
    set(CPACK_ARCHIVE_SDK_FILE_NAME "the-grand-loader-sdk-${TGL_RELEASE_VERSION}")
endif()
if(BUILD_PERFORMANCE_PATCH)
    list(APPEND CPACK_COMPONENTS_ALL performance_patch)
    set(CPACK_ARCHIVE_PERFORMANCE_PATCH_FILE_NAME "performance-patch-${TGL_RELEASE_VERSION}")
endif()
if(BUILD_SCRIPT_EXTENDER)
    list(APPEND CPACK_COMPONENTS_ALL script_extender other_mods)
    set(CPACK_ARCHIVE_SCRIPT_EXTENDER_FILE_NAME "script-extender-${TGL_RELEASE_VERSION}")
    set(CPACK_ARCHIVE_OTHER_MODS_FILE_NAME "the-grand-loader-other-mods-${TGL_RELEASE_VERSION}")
endif()
include(CPack)
