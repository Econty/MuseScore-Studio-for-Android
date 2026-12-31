# SPDX-License-Identifier: GPL-3.0-only
set(LIBTYPE STATIC)
set(ALSOFT_UTILS OFF CACHE BOOL "" FORCE)
set(ALSOFT_EXAMPLES OFF CACHE BOOL "" FORCE)
set(ALSOFT_INSTALL OFF CACHE BOOL "" FORCE)
set(ALSOFT_UPDATE_BUILD_VERSION OFF CACHE BOOL "" FORCE)
set(ALSOFT_BACKEND_OBOE OFF CACHE BOOL "" FORCE)
set(ALSOFT_REQUIRE_OPENSL ON CACHE BOOL "" FORCE)
FetchContent_Declare(openal_soft
    URL https://codeload.github.com/kcat/openal-soft/tar.gz/refs/tags/1.24.3
    URL_HASH SHA256=7e1fecdeb45e7f78722b776c5cf30bd33934b961d7fd2a11e0494e064cc631ce)
FetchContent_MakeAvailable(openal_soft)

add_library(musescore_android SHARED native_activity.cpp splash_renderer.cpp splash_audio.cpp android_documents.cpp editor_controls.cpp inspector_panel.cpp catalog_picker.cpp layout_dialog.cpp score_page_cache.cpp gles_painter.cpp
    gles_image_provider.cpp gles_raster.cpp android_font_fallback.cpp openal_playback.cpp sound_download.cpp home_screen.cpp workspace_layout.cpp window_controls.cpp
    panel_deck.cpp recent_scores.cpp)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../AndroidManifest.xml" android_port_version_line REGEX "android:versionName")
string(REGEX MATCH "v[0-9]+\\.[0-9]+\\.[0-9]+(\\.[0-9]+)?" android_port_version "${android_port_version_line}")
set_property(SOURCE native_activity.cpp APPEND PROPERTY COMPILE_DEFINITIONS ANDROID_PORT_VERSION="${android_port_version}")
target_link_libraries(musescore_android PRIVATE android_score android_soundfont OpenAL::OpenAL aaudio android log EGL GLESv2 jnigraphics)
target_link_options(musescore_android PRIVATE -Wl,--no-undefined -Wl,--exclude-libs,ALL)
# API 30+ bionic supports standardized ELF RELR and Android packed
# relocations. This reduces the installed library and relocation workload
# without removing exports, RTTI, exceptions or any feature.
if(CMAKE_SYSTEM_VERSION VERSION_GREATER_EQUAL 30 AND CMAKE_CXX_COMPILER_ID MATCHES "Clang")
    target_link_options(musescore_android PRIVATE -Wl,--pack-dyn-relocs=android+relr)
endif()
set_target_properties(musescore_android PROPERTIES CXX_VISIBILITY_PRESET hidden)
