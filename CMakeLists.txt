cmake_minimum_required(VERSION 3.20)
project(Keythock VERSION 0.1.0 LANGUAGES C CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
add_library(keythock_core src/core/arbiter.cpp src/audio/decoder.cpp src/assets/sound_bank.cpp
    src/assets/mechvibes_zip.cpp src/ui/mapping_model.cpp)
add_library(keythock_zip STATIC third_party/miniz.c)
target_compile_definitions(keythock_zip PUBLIC MINIZ_NO_STDIO MINIZ_NO_ARCHIVE_WRITING_APIS MINIZ_NO_ZLIB_COMPATIBLE_NAMES)
target_link_libraries(keythock_core PRIVATE keythock_zip)
target_include_directories(keythock_core PUBLIC src)
target_include_directories(keythock_core PUBLIC third_party)
enable_testing()
add_executable(keythock_tests tests/arbiter_test.cpp)
target_link_libraries(keythock_tests PRIVATE keythock_core)
add_test(NAME core COMMAND keythock_tests)
add_executable(keythock_asset_tests tests/asset_test.cpp)
target_link_libraries(keythock_asset_tests PRIVATE keythock_core)
add_test(NAME assets COMMAND keythock_asset_tests)
add_test(NAME default_skin COMMAND keythock_asset_tests --default-config "${CMAKE_CURRENT_SOURCE_DIR}/assets/soundpacks/default/soundpack.json")
add_executable(keythock_mapping_tests tests/mapping_test.cpp)
target_link_libraries(keythock_mapping_tests PRIVATE keythock_core)
add_test(NAME mapping COMMAND keythock_mapping_tests)

add_executable(keythock_locale_tests tests/locale_test.cpp)
target_link_libraries(keythock_locale_tests PRIVATE keythock_core)
add_test(NAME locales COMMAND keythock_locale_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales")
if(WIN32)
    target_link_libraries(keythock_core PRIVATE ole32 mfuuid)
    add_executable(Keythock WIN32
        src/app/main.cpp
        src/app/keythock.manifest
        src/ui/dpi.cpp
        src/input/raw_input.cpp
        src/audio/xaudio_sink.cpp
        src/ui/mapping_editor.cpp
        src/ui/settings_panel.cpp
        src/ui/localization.cpp
        src/ui/visual_theme.cpp
        src/ui/themed_controls.cpp
        src/ui/themed_menu.cpp
        src/platform/settings.cpp
        src/platform/startup.cpp)
    add_executable(keythock_visual_theme_tests tests/visual_theme_test.cpp src/ui/visual_theme.cpp src/ui/localization.cpp src/platform/settings.cpp)
    target_include_directories(keythock_visual_theme_tests PRIVATE src third_party)
    target_compile_definitions(keythock_visual_theme_tests PRIVATE UNICODE _UNICODE WINVER=0x0602 _WIN32_WINNT=0x0602 NOMINMAX)
    target_compile_options(keythock_visual_theme_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>)
    target_link_libraries(keythock_visual_theme_tests PRIVATE user32 gdi32)
    add_test(NAME visual_theme COMMAND keythock_visual_theme_tests)
    add_executable(keythock_controls_tests tests/themed_controls_test.cpp src/app/keythock.manifest
        src/ui/themed_controls.cpp src/ui/dpi.cpp)
    target_include_directories(keythock_controls_tests PRIVATE src)
    target_compile_definitions(keythock_controls_tests PRIVATE UNICODE _UNICODE WINVER=0x0602 _WIN32_WINNT=0x0602 NOMINMAX)
    target_compile_options(keythock_controls_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>)
    target_link_libraries(keythock_controls_tests PRIVATE user32 gdi32 comctl32 uxtheme)
    add_test(NAME themed_controls COMMAND keythock_controls_tests)
    add_executable(keythock_startup_tests tests/startup_test.cpp src/platform/startup.cpp)
    target_include_directories(keythock_startup_tests PRIVATE src)
    target_compile_definitions(keythock_startup_tests PRIVATE WINVER=0x0602 _WIN32_WINNT=0x0602 NOMINMAX)
    target_compile_options(keythock_startup_tests PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>)
    target_link_libraries(keythock_startup_tests PRIVATE advapi32)
    add_test(NAME startup COMMAND keythock_startup_tests)
    target_link_libraries(Keythock PRIVATE keythock_core user32 gdi32 shell32 ole32 wtsapi32 comctl32 comdlg32 uxtheme advapi32)
    target_compile_definitions(Keythock PRIVATE UNICODE _UNICODE WINVER=0x0602 _WIN32_WINNT=0x0602 NOMINMAX)
    target_compile_options(Keythock PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/W4;/utf-8>)
    add_executable(keythock_audio_tests tests/audio_test.cpp src/audio/xaudio_sink.cpp)
    target_link_libraries(keythock_audio_tests PRIVATE keythock_core)
    target_compile_definitions(keythock_audio_tests PRIVATE UNICODE _UNICODE WINVER=0x0602 _WIN32_WINNT=0x0602 NOMINMAX)
    add_test(NAME audio COMMAND keythock_audio_tests "${CMAKE_CURRENT_SOURCE_DIR}/assets/soundpacks/default/soundpack.json")
    file(GLOB language_catalogs CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/assets/locales/*.json")
    add_custom_target(keythock_runtime_assets
        COMMAND ${CMAKE_COMMAND} -E make_directory "$<TARGET_FILE_DIR:Keythock>/assets/locales"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${language_catalogs} "$<TARGET_FILE_DIR:Keythock>/assets/locales"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/themes" "$<TARGET_FILE_DIR:Keythock>/assets/themes"
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets/soundpacks/default" "$<TARGET_FILE_DIR:Keythock>/assets/soundpacks/default"
        VERBATIM)
    add_dependencies(Keythock keythock_runtime_assets)
    install(FILES ${language_catalogs} DESTINATION assets/locales)
    install(DIRECTORY assets/soundpacks/default DESTINATION assets/soundpacks)
    install(DIRECTORY assets/themes DESTINATION assets)
    install(TARGETS Keythock RUNTIME DESTINATION .)
    install(FILES USER_GUIDE.md LICENSE THIRD_PARTY_NOTICES.md DESTINATION .)
    install(FILES third_party/dr_libs_LICENSE third_party/stb_LICENSE third_party/json_LICENSE.MIT third_party/miniz_LICENSE DESTINATION licenses)
    install(FILES schemas/soundpack-v1.schema.json schemas/appearance-v1.schema.json DESTINATION docs)
endif()
