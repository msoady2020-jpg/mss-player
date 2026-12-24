# Core unit tests. Everything here runs without Qt, mpv or a GPU.

set(MSS_TEST_SOURCES
    test_main.cpp
    test_json.cpp
    test_str_time.cpp
    test_subtitles.cpp
    test_arabic.cpp
    test_organizer.cpp
    test_database.cpp
    test_settings.cpp
    test_shortcut.cpp
    test_pe_imports.cpp
    test_render_geometry.cpp
    test_adaptive.cpp
    test_hwdec.cpp
    test_probe.cpp
    test_scanner.cpp
    test_plugins.cpp
    test_dlna.cpp
    test_picture_auto.cpp
    test_audio_chain.cpp
    test_sleep_timer.cpp
    test_per_file_state.cpp
    test_file_associations.cpp
    test_quality_passport.cpp
    test_toolbox.cpp
    test_frame_fit.cpp
    test_bookmarks.cpp
    test_rescue_remote.cpp
    test_i18n.cpp
    test_playback_model.cpp
    test_engine_guard.cpp)

add_executable(mss_tests ${MSS_TEST_SOURCES} test_support.cpp)
target_compile_definitions(mss_tests PRIVATE MSS_SOURCE_DIR="${CMAKE_SOURCE_DIR}")
target_link_libraries(mss_tests PRIVATE mss_core)
target_include_directories(mss_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
mss_set_warnings(mss_tests)
add_test(NAME mss_core_tests COMMAND mss_tests)

# Real-media checks (ffmpeg-generated fixtures). Skipped automatically when the
# ffmpeg tools are not installed.
add_executable(mss_media_tests test_media_integration.cpp test_support.cpp)
target_link_libraries(mss_media_tests PRIVATE mss_core)
target_include_directories(mss_media_tests PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
mss_set_warnings(mss_media_tests)
add_test(NAME mss_media_tests COMMAND mss_media_tests)

# Optional headless playback smoke test: needs libmpv at runtime.
if(MSS_ENABLE_MPV)
    add_executable(mss_playback_smoke integration/playback_smoke.cpp)
    target_link_libraries(mss_playback_smoke PRIVATE mss_core)
    target_include_directories(mss_playback_smoke PRIVATE ${CMAKE_CURRENT_SOURCE_DIR})
    mss_set_warnings(mss_playback_smoke)
    add_test(NAME mss_playback_smoke COMMAND mss_playback_smoke --optional)
    set_tests_properties(mss_playback_smoke PROPERTIES SKIP_RETURN_CODE 77)
endif()
