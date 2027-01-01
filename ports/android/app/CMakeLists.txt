# SPDX-License-Identifier: GPL-3.0-only
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/../AndroidManifest.xml")

add_library(android_score STATIC
    score_session.cpp
    midi_import.cpp
    score_image_hash.cpp
    interface_preferences.cpp
    braille_music.cpp
    score_editor.cpp
    score_keyboard.cpp
    score_palettes.cpp
    "${MU_ROOT}/src/palette/internal/palettecreator.cpp"
    "${MU_ROOT}/src/notationscene/utilities/engravingitempreviewpainter.cpp"
    score_selection.cpp
    "${MU_ROOT}/src/notation/utilities/scorerangeutilities.cpp"
    score_navigation.cpp
    score_instruments.cpp
    score_metadata.cpp
    score_layout.cpp
    score_properties.cpp
    score_drumset.cpp
    score_text_styles.cpp
    score_inline_text.cpp
    score_parts.cpp
    score_timeline.cpp
    page_export.cpp
    vector_page_painter.cpp
    "${MU_ROOT}/src/importexport/lyricsexport/internal/lrcdata.cpp"
    "${MU_ROOT}/src/importexport/midi/internal/midiexport/exportmidi.cpp"
    "${MU_ROOT}/src/importexport/midi/internal/midishared/midifile.cpp"
    "${MU_ROOT}/src/framework/global/io/internal/memfilesystem.cpp")
target_sources(android_score PRIVATE braille_export.cpp)
target_sources(android_score PRIVATE video_score_layout.cpp)
target_include_directories(android_score PUBLIC
    "${MU_ROOT}"
    "${MU_ROOT}/src"
    "${MU_ROOT}/src/framework"
    "${MU_ROOT}/src/framework/global"
    "${MU_ROOT}/src/framework/draw"
    "${PROJECT_BINARY_DIR}")
target_link_libraries(android_score PUBLIC engraving muse::draw muse::global PRIVATE iex_musicxml iex_mei iex_guitarpro iex_tabledit)
# Experimental on-demand size build. Never enable for a public release until
# Android install/startup and visual parity have passed on real devices.
option(MUSE_ANDROID_PACK_FONTS "Compress packaged fonts losslessly with Brotli" OFF)
if(MUSE_ANDROID_PACK_FONTS)
    FetchContent_Declare(brotli_fonts
        URL https://codeload.github.com/google/brotli/tar.gz/refs/tags/v1.1.0
        URL_HASH SHA256=e720a6ca29428b803f4ad165371771f5398faba397edf6778837a18599ea13ff
        SOURCE_SUBDIR unused)
    FetchContent_MakeAvailable(brotli_fonts)
    file(GLOB BROTLI_FONT_DECODER_SOURCES CONFIGURE_DEPENDS
        "${brotli_fonts_SOURCE_DIR}/c/common/*.c" "${brotli_fonts_SOURCE_DIR}/c/dec/*.c")
    add_library(android_font_brotli STATIC ${BROTLI_FONT_DECODER_SOURCES})
    target_include_directories(android_font_brotli PUBLIC "${brotli_fonts_SOURCE_DIR}/c/include")
    target_compile_options(android_font_brotli PRIVATE $<$<CONFIG:MinSizeRel>:-Os>)
    target_link_libraries(android_score PRIVATE android_font_brotli)
    target_compile_definitions(android_score PRIVATE MUSE_ANDROID_PACK_FONTS)
endif()

option(MUSE_I18N_TRACE "Enable opt-in native localization lookup diagnostics" OFF)
if(MUSE_I18N_TRACE)
    target_compile_definitions(android_score PRIVATE MUSE_I18N_TRACE)
endif()
target_include_directories(android_score PRIVATE
    "${MU_ROOT}/src/framework/global/thirdparty/pugixml"
    "${MU_ROOT}/src/importexport/mei")

set(audio_dir "${MU_ROOT}/src/framework/audio")
add_subdirectory("${audio_dir}/thirdparty/fluidsynth" fluidsynth)
add_subdirectory("${audio_dir}/thirdparty/flac" flac)
add_subdirectory("${audio_dir}/thirdparty/lame" lame)
add_subdirectory("${audio_dir}/thirdparty/opusenc" opusenc)
target_compile_definitions(fluidsynth PRIVATE WITH_FLOAT)
if(CMAKE_C_COMPILER_ID MATCHES "GNU|Clang")
    target_compile_options(fluidsynth PRIVATE $<$<CONFIG:MinSizeRel>:-O3>)
endif()
# Use the built-in desktop DSP directly, independent of its Qt mixer frontend.
set(reverb_dir "${audio_dir}/engine/internal/fx/reverb")
add_library(android_mixer_fx STATIC mixer_engine.cpp native_fx.cpp "${reverb_dir}/reverbprocessor.cpp" "${reverb_dir}/ivndecorrelation.cpp")
target_include_directories(android_mixer_fx PRIVATE "${MU_ROOT}/src/framework" "${MU_ROOT}/src/framework/global" "${PROJECT_BINARY_DIR}")
target_link_libraries(android_mixer_fx PUBLIC muse::global)

add_library(android_soundfont STATIC soundfont_synth.cpp sound_packs.cpp audio_export.cpp aac_export.cpp
    "${audio_dir}/engine/internal/codecs/vorbisdecoder.cpp")
target_include_directories(android_soundfont PRIVATE "${audio_dir}" "${MU_ROOT}/src/framework" "${MU_ROOT}/src/framework/global")
target_link_libraries(android_soundfont PUBLIC fluidsynth PRIVATE android_mixer_fx flac lame opusenc)
target_sources(android_soundfont PRIVATE video_export.cpp)

if(ANDROID)
    target_link_libraries(android_soundfont PRIVATE mediandk)
    include(android_app.cmake)
else()
    add_executable(android_interface_localization_test ../tests/interface_localization.cpp)
    target_compile_options(android_interface_localization_test PRIVATE -UNDEBUG)
    add_executable(android_language_runtime_test ../tests/language_runtime.cpp)
    target_link_libraries(android_language_runtime_test PRIVATE android_score)
    target_compile_options(android_language_runtime_test PRIVATE -UNDEBUG)
    add_executable(android_native_fx_project_test ../tests/native_fx_project.cpp)
    target_link_libraries(android_native_fx_project_test PRIVATE android_score)
    target_compile_options(android_native_fx_project_test PRIVATE -UNDEBUG)
    add_executable(android_native_extensions_test ../tests/native_extensions.cpp)
    target_compile_options(android_native_extensions_test PRIVATE -UNDEBUG)
    add_executable(android_ime_viewport_test ../tests/ime_viewport.cpp)
    target_include_directories(android_ime_viewport_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_ime_viewport_test PRIVATE -UNDEBUG)
    add_executable(android_window_gestures_test ../tests/window_gestures.cpp panel_deck.cpp)
    target_include_directories(android_window_gestures_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_window_gestures_test PRIVATE -UNDEBUG)
    add_executable(android_ui_color_palette_test ../tests/ui_color_palette.cpp)
    target_include_directories(android_ui_color_palette_test PRIVATE "${MU_ROOT}/src/framework" "${MU_ROOT}/src/framework/global")
    target_compile_options(android_ui_color_palette_test PRIVATE -UNDEBUG)
    add_executable(android_export_dialog_test ../tests/export_dialog.cpp)
    target_include_directories(android_export_dialog_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_export_dialog_test PRIVATE -UNDEBUG)
    add_executable(android_braille_export_test ../tests/braille_export.cpp)
    target_link_libraries(android_braille_export_test PRIVATE android_score)
    add_executable(android_video_export_test ../tests/video_export.cpp)
    target_link_libraries(android_video_export_test PRIVATE android_soundfont android_score)
    add_executable(android_export_options_test ../tests/export_options.cpp)
    target_link_libraries(android_export_options_test PRIVATE android_score)
    target_compile_options(android_export_options_test PRIVATE -UNDEBUG)
    add_executable(android_score_drag_grid_test ../tests/score_drag_grid.cpp)
    target_include_directories(android_score_drag_grid_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_score_drag_grid_test PRIVATE -UNDEBUG)
    add_executable(android_score_touch_drag_test ../tests/score_touch_drag.cpp)
    target_compile_options(android_score_touch_drag_test PRIVATE -UNDEBUG)
    add_executable(android_score_preview_paper_test ../tests/score_preview_paper.cpp)
    target_compile_options(android_score_preview_paper_test PRIVATE -UNDEBUG)
    add_executable(android_learning_grid_test ../tests/learning_grid.cpp)
    target_compile_options(android_learning_grid_test PRIVATE -UNDEBUG)
    add_executable(android_scrollbar_geometry_test ../tests/scrollbar_geometry.cpp)
    target_include_directories(android_scrollbar_geometry_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_scrollbar_geometry_test PRIVATE -UNDEBUG)
    add_executable(android_form_controls_test ../tests/form_controls.cpp)
    target_include_directories(android_form_controls_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_form_controls_test PRIVATE -UNDEBUG)
    add_executable(android_ui_shape_test ../tests/ui_shape.cpp)
    target_include_directories(android_ui_shape_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_ui_shape_test PRIVATE -UNDEBUG)
    add_executable(android_workspace_score_controls_test ../tests/workspace_score_controls.cpp workspace_layout.cpp)
    target_compile_options(android_workspace_score_controls_test PRIVATE -UNDEBUG)
    add_executable(android_splash_scene_test ../tests/splash_scene.cpp)
    target_compile_options(android_splash_scene_test PRIVATE -UNDEBUG)
    add_executable(android_playback_follow_test ../tests/playback_follow.cpp)
    target_include_directories(android_playback_follow_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_playback_follow_test PRIVATE -UNDEBUG)
    add_executable(android_reader_page_layout_test ../tests/reader_page_layout.cpp)
    target_include_directories(android_reader_page_layout_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_reader_page_layout_test PRIVATE -UNDEBUG)
    add_executable(android_score_controls_layout_test ../tests/score_controls_layout.cpp)
    target_compile_options(android_score_controls_layout_test PRIVATE -UNDEBUG)
    add_executable(android_desktop_header_test ../tests/desktop_header.cpp)
    target_compile_options(android_desktop_header_test PRIVATE -UNDEBUG)
    add_executable(android_cloud_protocol_test ../tests/cloud_protocol.cpp)
    target_include_directories(android_cloud_protocol_test PRIVATE "${MU_ROOT}/src/framework")
    target_compile_options(android_cloud_protocol_test PRIVATE -UNDEBUG)
    add_executable(android_mixer_reset_gesture_test ../tests/mixer_reset_gesture.cpp)
    target_compile_options(android_mixer_reset_gesture_test PRIVATE -UNDEBUG)
    add_executable(android_mixer_meter_test ../tests/mixer_meter.cpp)
    target_compile_options(android_mixer_meter_test PRIVATE -UNDEBUG)
    add_executable(android_mixer_sound_categories_test ../tests/mixer_sound_categories.cpp)
    target_compile_options(android_mixer_sound_categories_test PRIVATE -UNDEBUG)
    target_include_directories(android_mixer_sound_categories_test PRIVATE "${MU_ROOT}/src/framework")
    add_executable(android_native_fx_test ../tests/native_fx.cpp native_fx.cpp)
    target_compile_options(android_native_fx_test PRIVATE -UNDEBUG)
    add_executable(android_native_fx_mixer_test ../tests/native_fx_mixer.cpp)
    target_link_libraries(android_native_fx_mixer_test PRIVATE android_mixer_fx)
    target_compile_options(android_native_fx_mixer_test PRIVATE -UNDEBUG)
    add_executable(android_mixer_test ../tests/mixer.cpp)
    target_link_libraries(android_mixer_test PRIVATE android_mixer_fx)
    target_compile_options(android_mixer_test PRIVATE -UNDEBUG)
    add_executable(android_mixer_routing_test ../tests/mixer_routing.cpp)
    target_link_libraries(android_mixer_routing_test PRIVATE android_soundfont android_mixer_fx)
    target_compile_options(android_mixer_routing_test PRIVATE -UNDEBUG)
    add_executable(android_score_smoke smoke.cpp inspector_panel.cpp editor_controls.cpp layout_dialog.cpp)
    target_link_libraries(android_score_smoke PRIVATE android_score)
    option(MUSE_BUILD_LINUX_UI "Build the Android port's Linux UI runner" OFF)
    if(MUSE_BUILD_LINUX_UI)
        include(linux_ui/target.cmake)
    endif()
endif()

include(vst3_host.cmake)

include(mnx_export.cmake)
