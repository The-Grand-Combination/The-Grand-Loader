# Unit tests of the code that does not need the game: ini and script text, .mod and .gui files, the exe header,
# the settings compared in the lobby, out-of-sync episodes, the worker pool, the rewritten game loops, the cut
# of texts, picture sizes, and the call hooks (on a buffer of our own). build.cmd runs them.
add_executable(tgl_tests
    main.cpp
    test_brigade_size.cpp
    test_build_manifest.cpp
    test_condition_order.cpp
    test_cut_text.cpp
    test_direct_immigration.cpp
    test_exe_header.cpp
    test_frame_stack.cpp
    test_goods_pools.cpp
    test_gui_insert.cpp
    test_hooks.cpp
    test_ini.cpp
    test_lender_order.cpp
    test_message_settings.cpp
    test_mod_files.cpp
    test_oos_episode.cpp
    test_picture_size.cpp
    test_script_text.cpp
    test_text_fit.cpp
    test_worker_pool.cpp
    ${CMAKE_SOURCE_DIR}/launcher/src/log.cpp
    ${CMAKE_SOURCE_DIR}/launcher/src/modlist.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/interface/mod_message_settings/version.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/interface/notice_popups/cut_text.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/memory/exe_header.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/multiplayer/build_manifest.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/multiplayer/build_settings.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/multiplayer/oos_episode.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/performance/goods_pool_loops.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/profilers/condition_order.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/performance/lender_order.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/features/stability/brigade_size.cpp
    ${CMAKE_SOURCE_DIR}/patch/src/parallel/worker_pool.cpp
    ${CMAKE_SOURCE_DIR}/script_extender/src/features/immigration/gui_insert.cpp
    ${CMAKE_SOURCE_DIR}/script_extender/src/game/script_text.cpp
    ${CMAKE_SOURCE_DIR}/script_extender/src/game/text_fit.cpp
)
target_include_directories(tgl_tests PRIVATE . ${CMAKE_SOURCE_DIR}/patch/src ${CMAKE_SOURCE_DIR}/script_extender/src)
target_link_libraries(tgl_tests PRIVATE tgl::support shell32)
target_compile_definitions(tgl_tests PRIVATE REPOSITORY_DIR="${CMAKE_SOURCE_DIR}")
add_test(NAME tgl_tests COMMAND tgl_tests)
