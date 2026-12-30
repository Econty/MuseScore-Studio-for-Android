# SPDX-License-Identifier: GPL-3.0-only
# Desktop's exact experimental MnxExporter, without the Qt-facing module,
# importer or schema validation dependencies (the writer only serializes).
option(MUSE_PORT_MNX_EXPORT "Enable original experimental MNX writer" ON)
if(MUSE_PORT_MNX_EXPORT)
    include(FetchContent)
    FetchContent_Declare(port_mnxdom
        GIT_REPOSITORY https://github.com/rpatters1/mnxdom.git
        GIT_TAG 488aa8757ec602c20ff8cf599a2c6857339d8e93
        GIT_SUBMODULES ""
        GIT_SUBMODULES_RECURSE FALSE
        SOURCE_SUBDIR unused)
    FetchContent_Declare(port_mnx_json
        GIT_REPOSITORY https://github.com/nlohmann/json.git
        GIT_TAG 55f93686c01528224f448c19128836e7df245f72
        SOURCE_SUBDIR unused)
    FetchContent_MakeAvailable(port_mnxdom port_mnx_json)
    # MNXDOM's version lookup lives in SchemaValidate.cpp. Export has no
    # dependency on the schema validator: derive its exact version from the
    # pinned MNXDOM repository’s own vendored W3C schema.
    file(READ "${port_mnxdom_SOURCE_DIR}/third_party/w3c-mnx/mnx-schema.json" mnx_schema_json)
    string(JSON mnx_schema_id GET "${mnx_schema_json}" "$id")
    string(REGEX MATCH "[0-9]+$" mnx_schema_version "${mnx_schema_id}")
    if(mnx_schema_version STREQUAL "")
        message(FATAL_ERROR "Pinned MNX schema ID has no numeric version")
    endif()
    set(mnx_dir "${MU_ROOT}/src/importexport/mnx")
    add_library(android_mnx_export STATIC
        mnx_schema_version.cpp
        "${port_mnxdom_SOURCE_DIR}/src/EnumerationMaps.cpp"
        "${port_mnxdom_SOURCE_DIR}/src/Implementations.cpp"
        "${mnx_dir}/internal/export/mnxexporter.cpp"
        "${mnx_dir}/internal/export/mnxexportglobal.cpp"
        "${mnx_dir}/internal/export/mnxexportlayouts.cpp"
        "${mnx_dir}/internal/export/mnxexportparts.cpp"
        "${mnx_dir}/internal/export/mnxexportsequences.cpp"
        "${mnx_dir}/internal/shared/mnxtypesconv.cpp")
    target_include_directories(android_mnx_export PUBLIC
        "${port_mnxdom_SOURCE_DIR}/src"
        "${port_mnx_json_SOURCE_DIR}/single_include"
        PRIVATE "${mnx_dir}" "${MU_ROOT}" "${MU_ROOT}/src" "${MU_ROOT}/src/framework" "${MU_ROOT}/src/framework/global")
    target_compile_definitions(android_mnx_export PUBLIC JSON_DISABLE_ENUM_SERIALIZATION=1
        PRIVATE PORT_MNX_SCHEMA_ID="${mnx_schema_id}" PORT_MNX_SCHEMA_VERSION=${mnx_schema_version})
    target_compile_options(android_mnx_export PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/Zc:preprocessor>)
    target_link_libraries(android_mnx_export PUBLIC engraving muse::global)
    target_link_libraries(android_score PRIVATE android_mnx_export)
    target_sources(android_score PRIVATE mnx_export.cpp)
    target_compile_definitions(android_score PUBLIC MUSE_PORT_MNX_EXPORT)
    if(NOT ANDROID)
        add_executable(android_mnx_export_test ../tests/mnx_export.cpp)
        target_link_libraries(android_mnx_export_test PRIVATE android_score android_mnx_export)
        target_compile_options(android_mnx_export_test PRIVATE -UNDEBUG)
    endif()
endif()
if(NOT ANDROID)
    add_executable(android_aac_export_test ../tests/aac_export.cpp aac_export.cpp)
    target_compile_options(android_aac_export_test PRIVATE -UNDEBUG)
endif()
