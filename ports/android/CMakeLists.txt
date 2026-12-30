# SPDX-License-Identifier: GPL-3.0-only
cmake_minimum_required(VERSION 3.22)
project(MuseScoreAndroid VERSION 4.7.8 LANGUAGES C CXX)
# Engine release and revision shared by the UI and IApplication metadata.
add_compile_definitions(MUSE_ANDROID_ENGINE_VERSION="${PROJECT_VERSION}" MUSE_ANDROID_ENGINE_REVISION="f40e076")

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POSITION_INDEPENDENT_CODE ON)
set(CMAKE_INCLUDE_CURRENT_DIR ON)
set(MUSE_FRAMEWORK_PATH "${CMAKE_CURRENT_LIST_DIR}/../..")
set(MU_ROOT "${MUSE_FRAMEWORK_PATH}")
set(THIRDPARTY_DIR "${MU_ROOT}/thirdparty")
list(PREPEND CMAKE_MODULE_PATH "${MU_ROOT}/buildscripts" "${MU_ROOT}/buildscripts/cmake" "${MU_ROOT}/src/framework/cmake")

set(MUSE_QT_SUPPORT OFF)
add_compile_definitions(MUSE_MODULE_DRAW_USE_FT_BITMAP)
set(MUSE_THREADS_SUPPORT ON)
set(MUSE_COMPILE_USE_UNITY ON)
set(MUSE_COMPILE_USE_PCH OFF)
set(MUSE_ENABLE_UNIT_TESTS OFF)
set(MUSE_MODULE_GLOBAL ON)
set(MUSE_MODULE_DRAW ON)
set(GLOBAL_NO_INTERNAL ON)
set(ENGRAVING_NO_ACCESSIBILITY ON)
set(MUE_BUILD_ENGRAVING_QML OFF)
set(MUE_BUILD_ENGRAVING_TESTS OFF)
set(MUE_BUILD_ENGRAVING_DEVTOOLS OFF)
set(MUE_BUILD_ENGRAVING_PLAYBACK OFF)

if(ANDROID)
    set(PLATFORM_DETECTED ON)
    set(OS_IS_ANDROID ON)
endif()
include(SetupBuildEnvironment)
include(MuseSetupConfiguration)
include(FetchContent)

# Use the Android or host compiler for the upstream font shaping library.
# Neither the Qt font backend nor externally built desktop libraries are needed.
FetchContent_Declare(harfbuzz
    URL https://codeload.github.com/harfbuzz/harfbuzz/tar.gz/refs/tags/12.3.0
    URL_HASH SHA256=e93af4816128fc0a02d2e84106fdfe36a3fde01086b723be8f0656a65562ca9e
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(harfbuzz)
set(MUSE_HARFBUZZ_SOURCE_DIR "${harfbuzz_SOURCE_DIR}")

FetchContent_Declare(nanosvg
    URL https://codeload.github.com/memononen/nanosvg/tar.gz/239e102ec2c691f2902e20ace2ed36ee4a35cfe6
    URL_HASH SHA256=2bc68bdb518d7800252042e5cad50a0ab321596f0cbf49ef2a752926329063d2
    SOURCE_SUBDIR unused)
FetchContent_MakeAvailable(nanosvg)
set(MUSE_NANOSVG_SOURCE_DIR "${nanosvg_SOURCE_DIR}")

include_directories("${THIRDPARTY_DIR}/dtl")
add_subdirectory("${MU_ROOT}/src/framework/global" global)
add_subdirectory("${MU_ROOT}/src/framework/draw" draw)
add_subdirectory("${MU_ROOT}/src/engraving" engraving)
set(MUSICXML_NO_INTERNAL ON)
set(MUE_BUILD_IMPORTEXPORT_TESTS OFF)
add_subdirectory("${MU_ROOT}/src/importexport/musicxml" musicxml)
set(MEI_NO_INTERNAL ON)
add_subdirectory("${MU_ROOT}/src/importexport/mei" mei)

add_subdirectory("${MU_ROOT}/src/importexport/guitarpro" guitarpro)
add_subdirectory("${MU_ROOT}/src/importexport/tabledit" tabledit)
target_link_libraries(iex_tabledit PRIVATE engraving)

add_subdirectory(app)
