# SPDX-License-Identifier: GPL-3.0-only
if(NOT CMAKE_SYSTEM_NAME STREQUAL "Linux")
    message(FATAL_ERROR "The port's Linux UI runner requires Linux")
endif()

find_path(MUSE_NDK_HEADERS android/native_activity.h
    HINTS "$ENV{ANDROID_NDK_HOME}/toolchains/llvm/prebuilt/linux-x86_64/sysroot/usr/include"
    REQUIRED)
find_path(MUSE_SDL2_HEADERS SDL.h PATH_SUFFIXES SDL2 REQUIRED)
find_path(MUSE_STB_HEADERS stb_image.h PATH_SUFFIXES stb REQUIRED)
find_library(MUSE_SDL2_LIBRARY NAMES SDL2 libSDL2-2.0.so.0 REQUIRED)
find_library(MUSE_EGL_LIBRARY NAMES EGL libEGL.so.1 REQUIRED)
find_library(MUSE_GLES_LIBRARY NAMES GLESv2 libGLESv2.so.2 REQUIRED)
find_package(OpenAL REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(MUSE_CURL REQUIRED IMPORTED_TARGET libcurl)
find_package(OpenSSL REQUIRED)
# Optional distribution/system fonts; no font files are bundled.
pkg_check_modules(MUSE_FONTCONFIG QUIET IMPORTED_TARGET fontconfig)

add_executable(android_lesson_cover_linux_test ../tests/lesson_cover_linux.cpp)
target_compile_options(android_lesson_cover_linux_test PRIVATE -UNDEBUG)
target_include_directories(android_lesson_cover_linux_test PRIVATE "${MUSE_STB_HEADERS}")
target_link_libraries(android_lesson_cover_linux_test PRIVATE PkgConfig::MUSE_CURL)

add_executable(musescore_linux linux_ui/platform.cpp linux_ui/documents.cpp linux_ui/linux_font_fallback.cpp native_activity.cpp splash_renderer.cpp splash_audio.cpp
    editor_controls.cpp inspector_panel.cpp catalog_picker.cpp layout_dialog.cpp score_page_cache.cpp gles_painter.cpp
    gles_image_provider.cpp gles_raster.cpp openal_playback.cpp sound_download.cpp home_screen.cpp workspace_layout.cpp
    window_controls.cpp panel_deck.cpp recent_scores.cpp)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../AndroidManifest.xml" version_line REGEX "android:versionName")
string(REGEX MATCH "v[0-9]+\\.[0-9]+\\.[0-9]+(\\.[0-9]+)?" port_version "${version_line}")
target_compile_definitions(musescore_linux PRIVATE MUSE_LINUX_UI EGL_NO_X11)
set_property(SOURCE native_activity.cpp APPEND PROPERTY COMPILE_DEFINITIONS ANDROID_PORT_VERSION="${port_version}")
target_include_directories(musescore_linux PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${MUSE_SDL2_HEADERS}" "${MUSE_SDL2_HEADERS}/../${CMAKE_LIBRARY_ARCHITECTURE}" "${MUSE_STB_HEADERS}")
target_compile_options(musescore_linux PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/linux_ui/ndk_compat.h"
    -idirafter "${MUSE_NDK_HEADERS}")
target_link_libraries(musescore_linux PRIVATE android_score android_soundfont OpenAL::OpenAL PkgConfig::MUSE_CURL OpenSSL::Crypto
    "${MUSE_SDL2_LIBRARY}" "${MUSE_EGL_LIBRARY}" "${MUSE_GLES_LIBRARY}")
if(MUSE_FONTCONFIG_FOUND)
    target_link_libraries(musescore_linux PRIVATE PkgConfig::MUSE_FONTCONFIG)
    set_property(SOURCE linux_ui/linux_font_fallback.cpp APPEND PROPERTY COMPILE_DEFINITIONS MUSE_LINUX_FONTCONFIG)
    add_executable(android_linux_font_resolver_test ../tests/linux_font_resolver.cpp)
    target_include_directories(android_linux_font_resolver_test PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/linux_ui")
    target_compile_options(android_linux_font_resolver_test PRIVATE -UNDEBUG)
    target_link_libraries(android_linux_font_resolver_test PRIVATE PkgConfig::MUSE_FONTCONFIG)
endif()

# Verify the actual buffered painter title after runtime language switching.
add_executable(android_window_overview_title_test ../tests/window_overview_title.cpp window_controls.cpp editor_controls.cpp)
target_compile_options(android_window_overview_title_test PRIVATE -UNDEBUG
    -include "${CMAKE_CURRENT_SOURCE_DIR}/linux_ui/ndk_compat.h" -idirafter "${MUSE_NDK_HEADERS}")
target_link_libraries(android_window_overview_title_test PRIVATE android_score)

# Exercise seek generation handover and real OpenAL streaming on a null device.
add_executable(android_openal_seek_test ../tests/openal_seek.cpp openal_playback.cpp)
target_compile_options(android_openal_seek_test PRIVATE -UNDEBUG
    -include "${CMAKE_CURRENT_SOURCE_DIR}/linux_ui/ndk_compat.h" -idirafter "${MUSE_NDK_HEADERS}")
target_link_libraries(android_openal_seek_test PRIVATE android_soundfont OpenAL::OpenAL)

# Start, stop and reopen the real native OpenAL plucks on a null device.
add_executable(android_splash_audio_test ../tests/splash_audio.cpp splash_audio.cpp)
target_compile_options(android_splash_audio_test PRIVATE -UNDEBUG)
target_link_libraries(android_splash_audio_test PRIVATE OpenAL::OpenAL)

# Private UI integration tests may serve the exact release pack bytes from a
# local fixture folder. This is explicitly disabled in every production build.
option(MUSE_PACKAGE_FIXTURE_TEST "Enable local verified package fixtures in the Linux test runner" OFF)
if(MUSE_PACKAGE_FIXTURE_TEST)
    target_compile_definitions(musescore_linux PRIVATE MUSE_PACKAGE_FIXTURE_TEST)
endif()
