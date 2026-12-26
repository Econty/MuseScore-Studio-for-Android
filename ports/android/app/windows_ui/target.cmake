set(MUSE_WINDOWS_DEPS "" CACHE PATH "Local Windows dependency prefix")
set(MUSE_WINDOWS_SDL "" CACHE PATH "SDL2 MinGW SDK")
set(MUSE_HOST_NDK_HEADERS "" CACHE PATH "Host-safe Android declarations")
if(NOT WIN32)
  message(FATAL_ERROR "This target is for Windows")
endif()
add_executable(musescore_windows linux_ui/platform.cpp windows_ui/documents.cpp native_activity.cpp
    editor_controls.cpp inspector_panel.cpp catalog_picker.cpp layout_dialog.cpp score_page_cache.cpp gles_painter.cpp
    gles_image_provider.cpp gles_raster.cpp openal_playback.cpp windows_ui/sound_download.cpp home_screen.cpp workspace_layout.cpp
    window_controls.cpp panel_deck.cpp recent_scores.cpp)
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/../AndroidManifest.xml" version_line REGEX "android:versionName")
string(REGEX MATCH "v[0-9]+[.][0-9]+[.][0-9]+" port_version "${version_line}")
target_compile_definitions(musescore_windows PRIVATE MUSE_LINUX_UI MUSE_WINDOWS_UI NOMINMAX _WIN32_WINNT=0x0A00)
set_property(SOURCE native_activity.cpp APPEND PROPERTY COMPILE_DEFINITIONS ANDROID_PORT_VERSION="${port_version}")
target_include_directories(musescore_windows PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}"
    "${CMAKE_CURRENT_SOURCE_DIR}/windows_ui"
    "${MUSE_WINDOWS_SDL}/include/SDL2" "${MUSE_WINDOWS_DEPS}/include" "${MUSE_WINDOWS_DEPS}/include/stb")
target_compile_options(musescore_windows PRIVATE -include "${CMAKE_CURRENT_SOURCE_DIR}/windows_ui/windows_compat.h"
    -idirafter "${MUSE_HOST_NDK_HEADERS}")
target_link_libraries(musescore_windows PRIVATE android_score android_soundfont
    "${MUSE_WINDOWS_SDL}/lib/libSDL2.dll.a"
    "${MUSE_WINDOWS_DEPS}/lib/libEGL.dll.a"
    "${MUSE_WINDOWS_DEPS}/lib/libGLESv2.dll.a"
    "${MUSE_WINDOWS_DEPS}/lib/libopenal.dll.a"
    ole32 uuid shell32 comdlg32 winmm winhttp bcrypt)

