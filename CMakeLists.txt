cmake_minimum_required(VERSION 3.22)

set(BACKLANE_RELEASE_VERSION "1.0.0" CACHE STRING
    "Release version used to configure Backlane")
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/backlane_version.cmake")
backlane_resolve_version("${BACKLANE_RELEASE_VERSION}"
    BACKLANE_PROJECT_VERSION BACKLANE_VERSION_STRING)
project(Backlane VERSION "${BACKLANE_PROJECT_VERSION}" LANGUAGES C CXX)

set(GENERATED_DIR "${CMAKE_BINARY_DIR}/generated")
set(BACKLANE_GENERATED_INCLUDE_DIR "${GENERATED_DIR}/sdk-build/include")
set(BACKLANE_GENERATED_INSTALL_INCLUDE_DIR "${GENERATED_DIR}/sdk-install/include")
file(MAKE_DIRECTORY "${BACKLANE_GENERATED_INCLUDE_DIR}/backlane/sdk")
file(MAKE_DIRECTORY "${BACKLANE_GENERATED_INSTALL_INCLUDE_DIR}/backlane/sdk")
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/version.h.in"
    "${BACKLANE_GENERATED_INCLUDE_DIR}/backlane/sdk/configured_version.h"
    @ONLY)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/version.h.in"
    "${BACKLANE_GENERATED_INSTALL_INCLUDE_DIR}/backlane/sdk/version.h"
    @ONLY)
# In-tree SDK consumers include headers through several internal targets; keep
# the configured release data available to the source-tree version header.
include_directories(BEFORE "${BACKLANE_GENERATED_INCLUDE_DIR}")
add_compile_definitions(BACKLANE_USE_CONFIGURED_VERSION=1)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "Backlane currently targets Windows x64 only")
endif()

enable_language(ASM_MASM)

option(BACKLANE_ENABLE_MSVC_MP
    "Enable MSVC /MP multi-processor compilation (disable when using sccache/ccache)" ON)
option(BACKLANE_ENABLE_PLUGIN_PCH
    "Enable shared precompiled headers for builtin plugins (disable when using sccache/ccache)" ON)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
if(MSVC)
    # Enable intra-project multi-processor compilation across all C/C++ targets
    # and let MSBuild schedule cl.exe across projects within the global core budget.
    if(BACKLANE_ENABLE_MSVC_MP)
        add_compile_options($<$<COMPILE_LANGUAGE:C,CXX>:/MP>)
    endif()
    set(CMAKE_VS_GLOBALS "UseMultiToolTask=true;EnforceProcessCountAcrossBuilds=true")
    # Embed object debug info (/Z7) instead of sharing vc14x.pdb (/Zi) so parallel
    # compiles never contend on mspdbsrv.exe; link.exe /DEBUG still emits standalone PDBs.
    foreach(backlane_z7_variable IN ITEMS
            CMAKE_C_FLAGS_DEBUG CMAKE_CXX_FLAGS_DEBUG
            CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_CXX_FLAGS_RELWITHDEBINFO)
        string(REPLACE "/Zi" "/Z7" ${backlane_z7_variable} "${${backlane_z7_variable}}")
    endforeach()
endif()
get_property(BACKLANE_IS_MULTI_CONFIG GLOBAL PROPERTY GENERATOR_IS_MULTI_CONFIG)
if(BACKLANE_IS_MULTI_CONFIG)
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin/$<CONFIG>")
else()
    set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
    set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")
endif()

# Development fixtures: the offline platform preview, the render fixtures and the
# plugin-side test harnesses. They belong to no release component, so the default
# build only produces the Runtime, Tools, SDK targets; enable them explicitly
# (`build.cmd fixtures`) when working on them.
option(BACKLANE_BUILD_TEST_FIXTURES
    "Build development fixtures (platform preview, render and plugin test harnesses)" OFF)

# Linker PDBs exist for the Symbols component alone, and no release publishes that
# component, so the default build does not produce them. `build.cmd symbols`
# (or -DBACKLANE_BUILD_SYMBOLS=ON) enables both generation and packaging.
option(BACKLANE_BUILD_SYMBOLS
    "Generate and package linker PDBs for the release components" OFF)
if(NOT BACKLANE_BUILD_SYMBOLS)
    # RelWithDebInfo is the shipped configuration, so its debug information only
    # fed the Symbols component; Debug keeps /Z7 for local debugging.
    foreach(backlane_debug_flag_variable IN ITEMS
            CMAKE_C_FLAGS_RELWITHDEBINFO CMAKE_CXX_FLAGS_RELWITHDEBINFO)
        string(REPLACE "/Zi" "" ${backlane_debug_flag_variable}
            "${${backlane_debug_flag_variable}}")
        string(REPLACE "/Z7" "" ${backlane_debug_flag_variable}
            "${${backlane_debug_flag_variable}}")
        string(STRIP "${${backlane_debug_flag_variable}}"
            ${backlane_debug_flag_variable})
    endforeach()
    foreach(backlane_debug_link_variable IN ITEMS
            CMAKE_EXE_LINKER_FLAGS_RELWITHDEBINFO
            CMAKE_SHARED_LINKER_FLAGS_RELWITHDEBINFO
            CMAKE_MODULE_LINKER_FLAGS_RELWITHDEBINFO)
        string(REPLACE "/debug" "" ${backlane_debug_link_variable}
            "${${backlane_debug_link_variable}}")
        string(REPLACE "/INCREMENTAL" "" ${backlane_debug_link_variable}
            "${${backlane_debug_link_variable}}")
        string(STRIP "${${backlane_debug_link_variable}}"
            ${backlane_debug_link_variable})
        set(${backlane_debug_link_variable}
            "${${backlane_debug_link_variable}} /INCREMENTAL:NO /OPT:REF /OPT:ICF")
    endforeach()
endif()

include(GNUInstallDirs)
include(CMakePackageConfigHelpers)

add_library(backlane_sdk INTERFACE)
add_library(Backlane::sdk ALIAS backlane_sdk)
set_target_properties(backlane_sdk PROPERTIES EXPORT_NAME sdk)
target_compile_features(backlane_sdk INTERFACE c_std_11 cxx_std_20)
target_compile_definitions(backlane_sdk INTERFACE
    $<BUILD_INTERFACE:BACKLANE_USE_CONFIGURED_VERSION=1>)
target_include_directories(backlane_sdk INTERFACE
    $<BUILD_INTERFACE:${BACKLANE_GENERATED_INCLUDE_DIR}>
    $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
    $<INSTALL_INTERFACE:${CMAKE_INSTALL_INCLUDEDIR}>)
include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/sdk/BacklanePlugin.cmake")

# Populate dependencies directly instead of starting an MSBuild sub-build for each.
if(POLICY CMP0168)
    cmake_policy(SET CMP0168 NEW)
endif()
include(FetchContent)
FetchContent_Declare(
    imgui
    URL https://github.com/ocornut/imgui/archive/refs/tags/v1.91.9b.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(imgui)

FetchContent_Declare(
    minhook
    URL https://github.com/TsudaKageyu/minhook/archive/refs/tags/v1.3.4.zip
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(minhook)

# Portable BLAKE3 produces the FIoHash metadata for generated compatibility containers.
FetchContent_Declare(
    blake3
    URL https://github.com/BLAKE3-team/BLAKE3/archive/refs/tags/1.3.1.zip
    URL_HASH SHA256=7a417e3571cde3199cb709d4f732709172ceb35f1ff740e4564faf72a79330c4
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(blake3)
add_library(backlane_blake3 STATIC
    "${blake3_SOURCE_DIR}/c/blake3.c"
    "${blake3_SOURCE_DIR}/c/blake3_dispatch.c"
    "${blake3_SOURCE_DIR}/c/blake3_portable.c")
target_include_directories(backlane_blake3 PUBLIC "${blake3_SOURCE_DIR}/c")
target_compile_definitions(backlane_blake3 PRIVATE
    BLAKE3_NO_SSE2 BLAKE3_NO_SSE41 BLAKE3_NO_AVX2 BLAKE3_NO_AVX512 BLAKE3_USE_NEON=0)

set(JSON_BuildTests OFF)
set(JSON_Install OFF)
set(JSON_MultipleHeaders OFF)
FetchContent_Declare(
    nlohmann_json
    URL https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(nlohmann_json)
unset(JSON_BuildTests)
unset(JSON_Install)
unset(JSON_MultipleHeaders)

set(JSON_VALIDATOR_INSTALL OFF)
set(JSON_VALIDATOR_BUILD_TESTS OFF)
set(JSON_VALIDATOR_BUILD_EXAMPLES OFF)
set(JSON_VALIDATOR_SHARED_LIBS OFF)
FetchContent_Declare(
    json_schema_validator
    URL https://github.com/pboettch/json-schema-validator/archive/refs/tags/2.3.0.tar.gz
    URL_HASH SHA256=2c00b50023c7d557cdaa71c0777f5bcff996c4efd7a539e58beaa4219fa2a5e1
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(json_schema_validator)
unset(JSON_VALIDATOR_INSTALL)
unset(JSON_VALIDATOR_BUILD_TESTS)
unset(JSON_VALIDATOR_BUILD_EXAMPLES)
unset(JSON_VALIDATOR_SHARED_LIBS)

# miniz provides the ZIP inflate used to install Dalamud-style plugin packages.
FetchContent_Declare(
    miniz
    URL https://github.com/richgel999/miniz/releases/download/3.0.2/miniz-3.0.2.zip
    URL_HASH SHA256=ada38db0b703a56d3dd6d57bf84a9c5d664921d870d8fea4db153979fb5332c5
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
FetchContent_MakeAvailable(miniz)
add_library(backlane_miniz STATIC "${miniz_SOURCE_DIR}/miniz.c")
target_include_directories(backlane_miniz PUBLIC "${miniz_SOURCE_DIR}")
if(MSVC)
    target_compile_options(backlane_miniz PRIVATE /w)
endif()

# Liquid glass shaders live in src/ui/shaders and are compiled at build time into
# bytecode headers, so the renderer never compiles HLSL at run time.
file(GLOB BACKLANE_GLASS_FXC_CANDIDATES
    "$ENV{ProgramFiles\(x86\)}/Windows Kits/10/bin/*/x64/fxc.exe")
list(SORT BACKLANE_GLASS_FXC_CANDIDATES COMPARE NATURAL ORDER DESCENDING)
set(BACKLANE_GLASS_FXC_HINTS "")
foreach(candidate IN LISTS BACKLANE_GLASS_FXC_CANDIDATES)
    get_filename_component(candidate_directory "${candidate}" DIRECTORY)
    list(APPEND BACKLANE_GLASS_FXC_HINTS "${candidate_directory}")
endforeach()
find_program(BACKLANE_GLASS_FXC fxc
    HINTS
        "${CMAKE_WINDOWS_KITS_10_DIR}/bin/${CMAKE_VS_WINDOWS_TARGET_PLATFORM_VERSION}/x64"
        ${BACKLANE_GLASS_FXC_HINTS}
    REQUIRED)
set(BACKLANE_GLASS_SHADER_DIR "${GENERATED_DIR}/backlane/shaders")
file(MAKE_DIRECTORY "${BACKLANE_GLASS_SHADER_DIR}")
set(BACKLANE_GLASS_SHADER_HEADERS "")
function(backlane_compile_glass_shader source entry profile variable)
    set(output "${BACKLANE_GLASS_SHADER_DIR}/${variable}.h")
    add_custom_command(
        OUTPUT "${output}"
        COMMAND "${BACKLANE_GLASS_FXC}" /nologo /O3 /Ges /T ${profile} /E ${entry}
                /Vn ${variable} /Fh "${output}" "${CMAKE_SOURCE_DIR}/${source}"
        DEPENDS "${CMAKE_SOURCE_DIR}/${source}"
        COMMENT "Compiling ${source} (${entry})"
        VERBATIM)
    set(BACKLANE_GLASS_SHADER_HEADERS ${BACKLANE_GLASS_SHADER_HEADERS} "${output}" PARENT_SCOPE)
endfunction()
backlane_compile_glass_shader(src/ui/shaders/glass_pass.hlsl vs_full vs_4_0 kGlassFullScreenVs)
backlane_compile_glass_shader(src/ui/shaders/glass_pass.hlsl ps_down ps_4_0 kGlassDownsamplePs)
backlane_compile_glass_shader(src/ui/shaders/glass_pass.hlsl ps_blur ps_4_0 kGlassBlurPs)
backlane_compile_glass_shader(src/ui/shaders/glass_surface.hlsl vs_quad vs_4_0 kGlassSurfaceVs)
backlane_compile_glass_shader(src/ui/shaders/glass_surface.hlsl ps_glass ps_4_0 kGlassSurfacePs)

add_library(backlane_imgui STATIC
    ${BACKLANE_GLASS_SHADER_HEADERS}
    src/ui/shaders/glass_pass.hlsl
    src/ui/shaders/glass_surface.hlsl
    src/ui/host_ui_service.cpp
    src/ui/liquid_glass.cpp
    src/ui/platform_ui_theme.cpp
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx11.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_dx12.cpp"
)
target_include_directories(backlane_imgui PUBLIC "${imgui_SOURCE_DIR}"
    PRIVATE include "${GENERATED_DIR}")
target_compile_definitions(backlane_imgui PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_imgui PRIVATE /W3 /EHsc)
target_link_libraries(backlane_imgui PUBLIC d3d11 d3d12 dxgi dxguid)
# The .hlsl files are listed for the IDE only; fxc builds them above.
set_source_files_properties(
    src/ui/shaders/glass_pass.hlsl src/ui/shaders/glass_surface.hlsl
    PROPERTIES HEADER_FILE_ONLY TRUE)

add_executable(proxy_generator tools/proxy_generator.cpp)
target_compile_definitions(proxy_generator PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

set(PROXY_DEF "${GENERATED_DIR}/dwmapi.def")
set(PROXY_ASM "${GENERATED_DIR}/dwmapi.asm")
set(PROXY_CPP "${GENERATED_DIR}/proxy_exports.cpp")
# This prefiltered 32px derivative keeps the one-level header texture close
# to its display size without imposing mip generation on generic UI assets.
file(TO_CMAKE_PATH "${CMAKE_SOURCE_DIR}/logo-header.png" BACKLANE_PLATFORM_LOGO_PATH)
file(TO_CMAKE_PATH "${CMAKE_SOURCE_DIR}/logo.png" BACKLANE_ESC_MENU_LOGO_PATH)
file(TO_CMAKE_PATH
    "${CMAKE_SOURCE_DIR}/apps/launcher/BacklaneLauncher.ico"
    BACKLANE_LAUNCHER_ICON_PATH)
set(PLATFORM_UI_RESOURCES_RC "${GENERATED_DIR}/platform_ui_resources.rc")
# The same artwork is compiled into the image's read-only data, because a core that is mapped without a
# loader cannot read its own resource directory once its headers are hidden. Generating it here keeps one
# source of truth: the PNGs above.
file(MAKE_DIRECTORY "${GENERATED_DIR}/backlane")
set(BACKLANE_EMBEDDED_ARTWORK_HPP "${GENERATED_DIR}/backlane/embedded_artwork.hpp")
if(NOT EXISTS "${BACKLANE_EMBEDDED_ARTWORK_HPP}" OR
   "${BACKLANE_PLATFORM_LOGO_PATH}" IS_NEWER_THAN "${BACKLANE_EMBEDDED_ARTWORK_HPP}" OR
   "${BACKLANE_ESC_MENU_LOGO_PATH}" IS_NEWER_THAN "${BACKLANE_EMBEDDED_ARTWORK_HPP}" OR
   "${CMAKE_SOURCE_DIR}/cmake/embedded_artwork.hpp.in" IS_NEWER_THAN "${BACKLANE_EMBEDDED_ARTWORK_HPP}")
    file(READ "${BACKLANE_PLATFORM_LOGO_PATH}" BACKLANE_PLATFORM_LOGO_HEX HEX)
    file(READ "${BACKLANE_ESC_MENU_LOGO_PATH}" BACKLANE_ESC_MENU_LOGO_HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1,"
        BACKLANE_PLATFORM_LOGO_BYTES "${BACKLANE_PLATFORM_LOGO_HEX}")
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1,"
        BACKLANE_ESC_MENU_LOGO_BYTES "${BACKLANE_ESC_MENU_LOGO_HEX}")
    string(LENGTH "${BACKLANE_PLATFORM_LOGO_HEX}" BACKLANE_PLATFORM_LOGO_HEX_LENGTH)
    string(LENGTH "${BACKLANE_ESC_MENU_LOGO_HEX}" BACKLANE_ESC_MENU_LOGO_HEX_LENGTH)
    math(EXPR BACKLANE_PLATFORM_LOGO_COUNT "${BACKLANE_PLATFORM_LOGO_HEX_LENGTH} / 2")
    math(EXPR BACKLANE_ESC_MENU_LOGO_COUNT "${BACKLANE_ESC_MENU_LOGO_HEX_LENGTH} / 2")
    configure_file(
        "${CMAKE_SOURCE_DIR}/cmake/embedded_artwork.hpp.in"
        "${BACKLANE_EMBEDDED_ARTWORK_HPP}" @ONLY)
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${BACKLANE_PLATFORM_LOGO_PATH}" "${BACKLANE_ESC_MENU_LOGO_PATH}")
set(LAUNCHER_RESOURCES_RC "${GENERATED_DIR}/BacklaneLauncher.rc")

file(MAKE_DIRECTORY "${GENERATED_DIR}")
set(BACKLANE_HOST_EN_US_CATALOG_FILE
    "${CMAKE_SOURCE_DIR}/locales/host/en-US.json")
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${BACKLANE_HOST_EN_US_CATALOG_FILE}")
file(READ "${BACKLANE_HOST_EN_US_CATALOG_FILE}" BACKLANE_HOST_EN_US_CATALOG_JSON)
set(BACKLANE_HOST_EN_US_CATALOG_LITERALS "")
string(LENGTH "${BACKLANE_HOST_EN_US_CATALOG_JSON}"
    BACKLANE_HOST_EN_US_CATALOG_LENGTH)
set(BACKLANE_HOST_EN_US_CATALOG_OFFSET 0)
while(BACKLANE_HOST_EN_US_CATALOG_OFFSET LESS BACKLANE_HOST_EN_US_CATALOG_LENGTH)
    math(EXPR BACKLANE_HOST_EN_US_CATALOG_REMAINING
        "${BACKLANE_HOST_EN_US_CATALOG_LENGTH} - ${BACKLANE_HOST_EN_US_CATALOG_OFFSET}")
    # Each chunk becomes its own raw string literal, which /utf-8 decodes on its own, so a chunk
    # must end on a line break: a fixed byte count can cut a multi-byte character in two.
    if(BACKLANE_HOST_EN_US_CATALOG_REMAINING GREATER 8000)
        string(SUBSTRING "${BACKLANE_HOST_EN_US_CATALOG_JSON}"
            ${BACKLANE_HOST_EN_US_CATALOG_OFFSET} 8000
            BACKLANE_HOST_EN_US_CATALOG_WINDOW)
        string(FIND "${BACKLANE_HOST_EN_US_CATALOG_WINDOW}" "\n"
            BACKLANE_HOST_EN_US_CATALOG_BREAK REVERSE)
        if(BACKLANE_HOST_EN_US_CATALOG_BREAK LESS 0)
            message(FATAL_ERROR "locales/host/en-US.json has a line longer than 8000 bytes")
        endif()
        math(EXPR BACKLANE_HOST_EN_US_CATALOG_CHUNK_LENGTH
            "${BACKLANE_HOST_EN_US_CATALOG_BREAK} + 1")
    else()
        set(BACKLANE_HOST_EN_US_CATALOG_CHUNK_LENGTH
            ${BACKLANE_HOST_EN_US_CATALOG_REMAINING})
    endif()
    string(SUBSTRING "${BACKLANE_HOST_EN_US_CATALOG_JSON}"
        ${BACKLANE_HOST_EN_US_CATALOG_OFFSET}
        ${BACKLANE_HOST_EN_US_CATALOG_CHUNK_LENGTH}
        BACKLANE_HOST_EN_US_CATALOG_CHUNK)
    string(APPEND BACKLANE_HOST_EN_US_CATALOG_LITERALS
        "    R\"backlane_catalog(${BACKLANE_HOST_EN_US_CATALOG_CHUNK})backlane_catalog\"\n")
    math(EXPR BACKLANE_HOST_EN_US_CATALOG_OFFSET
        "${BACKLANE_HOST_EN_US_CATALOG_OFFSET} + ${BACKLANE_HOST_EN_US_CATALOG_CHUNK_LENGTH}")
endwhile()
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/i18n_embedded_catalog.hpp.in"
    "${GENERATED_DIR}/backlane/i18n_embedded_catalog.hpp"
    @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/locales/host/en-US.json"
    "${CMAKE_SOURCE_DIR}/schemas/plugin-manifest.schema.json"
    "${CMAKE_SOURCE_DIR}/schemas/build-profile.schema.json"
    "${CMAKE_SOURCE_DIR}/schemas/repository-cache.schema.json"
    "${CMAKE_SOURCE_DIR}/schemas/repository-config.schema.json"
    "${CMAKE_SOURCE_DIR}/schemas/repository-index.schema.json"
    "${CMAKE_SOURCE_DIR}/logo-header.png"
    "${CMAKE_SOURCE_DIR}/logo.png"
    "${CMAKE_SOURCE_DIR}/apps/launcher/assets/mod-placeholder.png"
    "${CMAKE_SOURCE_DIR}/apps/launcher/assets/afdian-sponsor.png"
    "${CMAKE_SOURCE_DIR}/apps/launcher/assets/kofi.png"
    "${CMAKE_SOURCE_DIR}/apps/launcher/BacklaneLauncher.ico")
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/platform_ui_resources.rc.in"
    "${PLATFORM_UI_RESOURCES_RC}"
    @ONLY)
configure_file(
    "${CMAKE_SOURCE_DIR}/apps/launcher/BacklaneLauncher.rc.in"
    "${LAUNCHER_RESOURCES_RC}"
    @ONLY)
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/plugin-manifest.schema.json"
    BACKLANE_PLUGIN_MANIFEST_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/plugin_manifest_schema.hpp.in"
    "${GENERATED_DIR}/plugin_manifest_schema.hpp"
    @ONLY)
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/plugin-profile.schema.json"
    BACKLANE_PLUGIN_PROFILE_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/plugin_profile_schema.hpp.in"
    "${GENERATED_DIR}/plugin_profile_schema.hpp"
    @ONLY)
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
    "${CMAKE_SOURCE_DIR}/schemas/plugin-profile.schema.json")
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/build-profile.schema.json"
    BACKLANE_BUILD_PROFILE_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/build_profile_schema.hpp.in"
    "${GENERATED_DIR}/build_profile_schema.hpp"
    @ONLY)
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/repository-index.schema.json"
    BACKLANE_REPOSITORY_INDEX_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/repository_index_schema.hpp.in"
    "${GENERATED_DIR}/repository_index_schema.hpp"
    @ONLY)
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/repository-config.schema.json"
    BACKLANE_REPOSITORY_CONFIG_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/repository_config_schema.hpp.in"
    "${GENERATED_DIR}/repository_config_schema.hpp"
    @ONLY)
file(READ
    "${CMAKE_SOURCE_DIR}/schemas/repository-cache.schema.json"
    BACKLANE_REPOSITORY_CACHE_SCHEMA_JSON)
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/repository_cache_schema.hpp.in"
    "${GENERATED_DIR}/repository_cache_schema.hpp"
    @ONLY)
set(BACKLANE_SOURCE_COMMIT "")
set(BACKLANE_SOURCE_DIRTY true)
find_package(Git QUIET)
if(GIT_FOUND)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" rev-parse HEAD
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        RESULT_VARIABLE BACKLANE_GIT_REVISION_RESULT
        OUTPUT_VARIABLE BACKLANE_SOURCE_COMMIT
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    execute_process(
        COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
        WORKING_DIRECTORY "${CMAKE_SOURCE_DIR}"
        RESULT_VARIABLE BACKLANE_GIT_STATUS_RESULT
        OUTPUT_VARIABLE BACKLANE_GIT_STATUS
        OUTPUT_STRIP_TRAILING_WHITESPACE
        ERROR_QUIET)
    if(BACKLANE_GIT_REVISION_RESULT EQUAL 0 AND
       BACKLANE_GIT_STATUS_RESULT EQUAL 0 AND
       BACKLANE_GIT_STATUS STREQUAL "")
        set(BACKLANE_SOURCE_DIRTY false)
    endif()
endif()
configure_file(
    "${CMAKE_SOURCE_DIR}/cmake/build_provenance.hpp.in"
    "${GENERATED_DIR}/build_provenance.hpp"
    @ONLY)

add_custom_command(
    OUTPUT "${PROXY_DEF}" "${PROXY_ASM}" "${PROXY_CPP}"
    COMMAND "${CMAKE_COMMAND}" -E make_directory "${GENERATED_DIR}"
    COMMAND $<TARGET_FILE:proxy_generator>
            "${CMAKE_SOURCE_DIR}/config/dwmapi.exports" "${GENERATED_DIR}"
    DEPENDS proxy_generator "${CMAKE_SOURCE_DIR}/config/dwmapi.exports"
    VERBATIM
)

add_library(ue5mem_memory STATIC
    src/platform/windows/memory.cpp
    src/platform/windows/pattern.cpp)
target_include_directories(ue5mem_memory PUBLIC include)
target_compile_definitions(
    ue5mem_memory PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(ue5mem_memory PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(ue5mem_memory PUBLIC Psapi)

add_library(backlane_i18n STATIC src/i18n/i18n.cpp)
target_include_directories(
    backlane_i18n PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_i18n PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
# The embedded catalog is a raw string literal holding UTF-8; without /utf-8 MSVC decodes it
# with the local code page and the bytes become ill-formed at parse time.
target_compile_options(backlane_i18n PRIVATE /W4 /permissive- /EHsc /utf-8)
target_link_libraries(backlane_i18n PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_config STATIC src/platform/windows/config.cpp)
target_include_directories(backlane_config PUBLIC include)
target_compile_definitions(
    backlane_config PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_config PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_config PUBLIC backlane_i18n)

add_library(backlane_telemetry STATIC src/services/telemetry.cpp)
target_include_directories(backlane_telemetry PUBLIC include)
target_compile_definitions(backlane_telemetry PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_telemetry PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_telemetry PRIVATE winhttp bcrypt shell32 ole32 nlohmann_json::nlohmann_json)

add_library(backlane_bootstrap_client STATIC src/bootstrap/bootstrap_client.cpp)
target_include_directories(backlane_bootstrap_client PUBLIC include)
target_compile_definitions(
    backlane_bootstrap_client PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_bootstrap_client PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_internal_memory_services STATIC
    src/platform/windows/module_memory_service.cpp
    src/platform/windows/pattern_service.cpp)
target_include_directories(backlane_internal_memory_services PUBLIC include)
target_compile_definitions(
    backlane_internal_memory_services PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_internal_memory_services PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_internal_memory_services PUBLIC ue5mem_memory)

add_library(backlane_build_profile STATIC src/game/ue5/build_profile.cpp)
target_include_directories(
    backlane_build_profile PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_build_profile PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_build_profile PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_build_profile
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator
            ue5mem_memory bcrypt Version)

add_library(backlane_udp_packet_parser STATIC src/diagnostics/udp_packet_parser.cpp)
target_include_directories(backlane_udp_packet_parser PUBLIC include)
target_compile_definitions(
    backlane_udp_packet_parser PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_udp_packet_parser PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_npcap_capture STATIC src/diagnostics/npcap_capture.cpp)
target_include_directories(backlane_npcap_capture PUBLIC include)
target_compile_definitions(
    backlane_npcap_capture PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_npcap_capture PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_npcap_capture PUBLIC Ws2_32)

add_library(backlane_ue5_bit_reader STATIC src/game/ue5/ue5_bit_reader.cpp)
target_include_directories(backlane_ue5_bit_reader PUBLIC include)
target_compile_definitions(
    backlane_ue5_bit_reader PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ue5_bit_reader PRIVATE /W4 /permissive- /EHsc)

add_library(
    backlane_ue5_network_deserializer STATIC src/game/ue5/ue5_network_deserializer.cpp)
target_include_directories(backlane_ue5_network_deserializer PUBLIC include)
target_compile_definitions(
    backlane_ue5_network_deserializer PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ue5_network_deserializer PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_ue5_network_deserializer PUBLIC backlane_ue5_bit_reader)
target_link_libraries(backlane_build_profile PUBLIC backlane_ue5_network_deserializer)

add_library(backlane_signature_updater STATIC src/services/signature_updater.cpp)
target_include_directories(backlane_signature_updater PUBLIC include
    PRIVATE "${minhook_SOURCE_DIR}/src/hde")
target_compile_definitions(backlane_signature_updater PUBLIC
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_signature_updater PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_signature_updater PUBLIC ue5mem_memory
    PRIVATE backlane_reliable_storage minhook nlohmann_json::nlohmann_json)

add_library(backlane_symbol_resolver STATIC src/game/ue5/symbol_resolver.cpp)
target_include_directories(backlane_symbol_resolver PUBLIC include)
target_compile_definitions(
    backlane_symbol_resolver PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_symbol_resolver PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_symbol_resolver PUBLIC backlane_build_profile backlane_internal_memory_services backlane_artifact_crypto
    backlane_signature_updater)

add_library(backlane_ue5_ftext STATIC src/game/ue5/ue5_ftext.cpp)
target_include_directories(backlane_ue5_ftext PUBLIC include)
target_compile_options(backlane_ue5_ftext PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_ue5_ftext PUBLIC backlane_symbol_resolver)

add_library(backlane_ue5_reflection_query STATIC src/game/ue5/ue5_reflection_query.cpp)
target_include_directories(backlane_ue5_reflection_query PUBLIC include)
target_compile_definitions(
    backlane_ue5_reflection_query PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ue5_reflection_query PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_ue5_reflection_query PUBLIC backlane_symbol_resolver backlane_ue5_ftext)

add_library(backlane_ue5_network_profile STATIC src/game/ue5/ue5_network_profile.cpp)
target_include_directories(backlane_ue5_network_profile PUBLIC include)
target_compile_definitions(
    backlane_ue5_network_profile PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ue5_network_profile PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_ue5_network_profile
    PUBLIC backlane_symbol_resolver backlane_ue5_network_deserializer)

add_library(backlane_adapter_services STATIC
    src/game/ue5/adapter_service_registry.cpp
    src/game/ue5/ue5_assets.cpp
    src/game/ue5/ue5_pak.cpp
    src/game/ue5/ue5_cooked_properties.cpp
    src/game/ue5/ue5_cooked_schema.cpp
    src/game/ue5/ue5_mod_compatibility.cpp
    src/game/ue5/ue5_object_lookup.cpp
    src/game/ue5/ue5_process_event.cpp
    src/game/ue5/ue5_process_event_hook.cpp
    src/game/ue5/ue5_actor_process_event_hook.cpp
    src/game/ue5/ue5_adapter.cpp

    src/game/ue5/game_tick_hook.cpp
    src/game/ue5/ue5_streaming_source_override.cpp
    src/game/ue5/ue5_outbound_bit_count_probe.cpp)
target_include_directories(backlane_adapter_services PUBLIC include)
target_compile_definitions(
    backlane_adapter_services PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_adapter_services PRIVATE /W4 /permissive- /EHsc /utf-8)
target_link_libraries(
    backlane_adapter_services
    PUBLIC backlane_symbol_resolver backlane_hook_manager backlane_minhook_backend backlane_ue5_ftext
    PRIVATE backlane_blake3 backlane_memory_files bcrypt)

add_library(backlane_memory_files STATIC src/platform/windows/memory_files.cpp)
target_include_directories(backlane_memory_files PUBLIC include)
target_compile_definitions(backlane_memory_files PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_memory_files PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_memory_files PUBLIC backlane_minhook_backend)

add_library(backlane_websocket_server STATIC src/platform/windows/websocket_server.cpp)
target_include_directories(backlane_websocket_server PUBLIC include)
target_compile_definitions(
    backlane_websocket_server PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_websocket_server PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_websocket_server PUBLIC Ws2_32 bcrypt)

add_library(backlane_web_server STATIC src/platform/windows/web_server.cpp)
target_include_directories(backlane_web_server PUBLIC include)
target_compile_definitions(
    backlane_web_server PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_web_server PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_web_server PUBLIC backlane_reliable_storage backlane_plugin_runtime Ws2_32 bcrypt)

add_library(backlane_ue5_profile_runtime STATIC
    src/game/ue5/ue5_profile_runtime.cpp
)
target_include_directories(backlane_ue5_profile_runtime PUBLIC include)
target_compile_definitions(
    backlane_ue5_profile_runtime PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ue5_profile_runtime PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_ue5_profile_runtime PUBLIC backlane_adapter_services backlane_ue5_reflection_query
    PRIVATE nlohmann_json::nlohmann_json)

# Runtime pak mod loading: discovers containers under the game's Paks directory, mounts them through
# the resolved FPakPlatformFile, and reconciles the mounted set with the directory (hot swap).
add_library(backlane_pak_mod_runtime STATIC src/runtime/pak_mod_runtime.cpp)
target_include_directories(backlane_pak_mod_runtime PUBLIC include)
target_compile_definitions(
    backlane_pak_mod_runtime PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_pak_mod_runtime PRIVATE /W4 /permissive- /EHsc /utf-8)
target_link_libraries(
    backlane_pak_mod_runtime PUBLIC backlane_adapter_services
    PRIVATE nlohmann_json::nlohmann_json backlane_pak_mod_catalog)

add_library(ue5mem_core STATIC
    src/diagnostics/analyzer.cpp
    src/diagnostics/diagnostic_pipe_service.cpp
    src/diagnostics/json.cpp
    src/diagnostics/pipe_server.cpp
    src/runtime/service_graph_diagnostics.cpp)
target_include_directories(ue5mem_core PUBLIC include)
target_compile_definitions(ue5mem_core PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(ue5mem_core PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    ue5mem_core
    PUBLIC backlane_config backlane_internal_memory_services ue5mem_memory Advapi32
    PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_runtime_kernel STATIC src/runtime/runtime_session.cpp)
target_include_directories(backlane_runtime_kernel PUBLIC include)
target_compile_definitions(
    backlane_runtime_kernel PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_runtime_kernel PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_dispatcher STATIC src/runtime/dispatcher.cpp)
target_include_directories(backlane_dispatcher PUBLIC include)
target_compile_definitions(
    backlane_dispatcher PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_dispatcher PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_runtime_dispatchers STATIC src/runtime/runtime_dispatchers.cpp)
target_include_directories(backlane_runtime_dispatchers PUBLIC include)
target_compile_definitions(
    backlane_runtime_dispatchers PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_runtime_dispatchers PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_runtime_dispatchers PUBLIC backlane_dispatcher)

add_library(backlane_structured_logger STATIC
    src/services/log_retention.cpp
    src/services/structured_logger.cpp)
target_include_directories(backlane_structured_logger PUBLIC include)
target_compile_definitions(
    backlane_structured_logger PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_structured_logger PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_crash_reporter STATIC src/diagnostics/crash_reporter.cpp)
target_include_directories(backlane_crash_reporter PUBLIC include)
target_compile_definitions(
    backlane_crash_reporter PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_crash_reporter PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_reliable_storage STATIC src/services/reliable_storage.cpp)
add_library(backlane_pak_mod_catalog STATIC
    src/game/ue5/mod_container.cpp
    src/game/ue5/pak_mod_catalog.cpp
    src/game/ue5/mod_group_names.cpp)
set_source_files_properties(
    src/game/ue5/pak_mod_catalog.cpp
    src/game/ue5/mod_group_names.cpp
    src/game/ue5/mod_container.cpp
    PROPERTIES COMPILE_OPTIONS "/GL-")
target_include_directories(backlane_pak_mod_catalog PUBLIC include)
target_compile_definitions(backlane_pak_mod_catalog PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_pak_mod_catalog PRIVATE /W4 /permissive- /EHsc /utf-8)
target_link_libraries(backlane_pak_mod_catalog PUBLIC backlane_artifact_crypto backlane_reliable_storage nlohmann_json::nlohmann_json)
target_include_directories(backlane_reliable_storage PUBLIC include)
target_compile_definitions(
    backlane_reliable_storage PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_reliable_storage PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_artifact_crypto STATIC src/repository/artifact_crypto.cpp)
target_include_directories(backlane_artifact_crypto PUBLIC include)
target_compile_definitions(
    backlane_artifact_crypto PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_artifact_crypto PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_artifact_crypto PUBLIC bcrypt)

add_library(backlane_launcher_proxy STATIC src/launcher/proxy_installation.cpp)
target_include_directories(backlane_launcher_proxy PUBLIC include)
target_compile_definitions(
    backlane_launcher_proxy PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_launcher_proxy PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_launcher_proxy PUBLIC backlane_artifact_crypto)

add_library(backlane_launcher_configuration STATIC src/launcher/configuration.cpp)
target_include_directories(backlane_launcher_configuration PUBLIC include)
target_compile_definitions(
    backlane_launcher_configuration PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_launcher_configuration PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_launcher_configuration
    PRIVATE nlohmann_json::nlohmann_json Advapi32)

add_library(backlane_manual_map STATIC
    src/launcher/import_procedure.cpp
    src/launcher/manual_map.cpp
    src/launcher/manual_map_remote.asm
    src/launcher/manual_map_hijack.asm
    src/launcher/manual_map_load_library.asm)
target_include_directories(backlane_manual_map PUBLIC include)
target_compile_definitions(
    backlane_manual_map PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_manual_map PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc>)
target_link_libraries(backlane_manual_map PUBLIC Advapi32 Psapi)

# The NTEGameHook library that hides the official launcher's window and asks it to start the game is no
# longer part of this build: the launcher only ever loads it from the kAutoStartOfficialClient path in
# apps/launcher/main.cpp, that switch is off, so the DLL was built and shipped for nothing. Its source
# stays at src/launcher/hook/nte_game_hook.cpp without a build rule; bringing it back means adding the
# target here, in BACKLANE_RELEASE_PE_TARGETS and as a GameRuntime install component.

add_library(backlane_semver STATIC src/plugin/semver.cpp)
target_include_directories(backlane_semver PUBLIC include)
target_compile_definitions(
    backlane_semver PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_semver PRIVATE /W4 /permissive- /EHsc)

# The launcher's own update check. It reads a GitHub release, decides whether that release is newer
# than this build, and publishes the downloaded package over the installation. It sits beside the
# proxy installer because it reuses that installer's list of files an update must not overwrite.
add_library(backlane_launcher_release STATIC src/launcher/release_update.cpp)
target_include_directories(backlane_launcher_release PUBLIC include)
target_compile_definitions(
    backlane_launcher_release PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_launcher_release PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_launcher_release
    PUBLIC backlane_launcher_proxy backlane_semver
    PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_plugin_manifest STATIC
    src/plugin/plugin_manifest.cpp
    src/plugin/plugin_capability_policy.cpp)
target_include_directories(
    backlane_plugin_manifest PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_plugin_manifest PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_manifest PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_plugin_manifest
    PUBLIC backlane_semver
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator)

add_library(backlane_plugin_profile STATIC src/plugin/plugin_profile.cpp)
target_include_directories(backlane_plugin_profile PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(backlane_plugin_profile PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_profile PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_plugin_profile
    PUBLIC backlane_reliable_storage nlohmann_json::nlohmann_json
    PRIVATE nlohmann_json_schema_validator::validator)

add_library(backlane_plugin_compatibility STATIC src/plugin/plugin_compatibility.cpp)
target_include_directories(backlane_plugin_compatibility PUBLIC include)
target_compile_definitions(
    backlane_plugin_compatibility PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_compatibility PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_plugin_compatibility PUBLIC backlane_plugin_manifest)

add_library(backlane_plugin_package STATIC src/plugin/plugin_package.cpp)
target_include_directories(backlane_plugin_package PUBLIC include)
target_compile_definitions(
    backlane_plugin_package PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_package PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_artifact_bundle STATIC src/repository/artifact_bundle.cpp)
target_include_directories(backlane_artifact_bundle PUBLIC include)
target_compile_definitions(
    backlane_artifact_bundle PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_artifact_bundle PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_artifact_bundle PUBLIC backlane_artifact_crypto backlane_plugin_package)

add_library(backlane_repository_index STATIC src/repository/repository_index.cpp)
target_include_directories(
    backlane_repository_index PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_repository_index PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_repository_index PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_repository_index
    PUBLIC backlane_semver backlane_artifact_crypto
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator)

add_library(backlane_repository_configuration STATIC
    src/repository/repository_configuration.cpp)
target_include_directories(
    backlane_repository_configuration PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_repository_configuration PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_repository_configuration PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_repository_configuration
    PUBLIC backlane_repository_index
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator)

add_library(backlane_repository_policy STATIC
    src/repository/repository_policy.cpp)
target_include_directories(
    backlane_repository_policy PUBLIC include PRIVATE "${GENERATED_DIR}")
target_compile_definitions(
    backlane_repository_policy PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_repository_policy PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_repository_policy
    PUBLIC backlane_repository_configuration
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator)

add_library(backlane_runtime_launch STATIC
    src/repository/runtime_launch.cpp)
target_include_directories(backlane_runtime_launch PUBLIC include)
target_compile_definitions(
    backlane_runtime_launch PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_runtime_launch PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_update_transaction STATIC src/repository/update_transaction.cpp)
target_include_directories(backlane_update_transaction PUBLIC include)
target_compile_definitions(
    backlane_update_transaction PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_update_transaction PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_update_transaction PUBLIC
    backlane_repository_index backlane_artifact_bundle backlane_build_profile backlane_plugin_manifest
    PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_repository_network STATIC src/repository/repository_network.cpp)
target_include_directories(backlane_repository_network PUBLIC include)
target_compile_definitions(
    backlane_repository_network PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_repository_network PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_repository_network PUBLIC winhttp Shlwapi)

add_library(backlane_repository_coordinator STATIC
    src/repository/repository_coordinator.cpp
    src/repository/plugin_repository_config.cpp
    src/repository/plugin_list.cpp
    src/repository/safe_zip.cpp)
target_include_directories(backlane_repository_coordinator PUBLIC include)
target_compile_definitions(
    backlane_repository_coordinator PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_repository_coordinator PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_repository_coordinator
    PUBLIC backlane_repository_network backlane_semver backlane_miniz
        nlohmann_json::nlohmann_json
    PRIVATE backlane_artifact_crypto backlane_plugin_manifest backlane_plugin_package)

add_library(backlane_plugin_catalog STATIC src/plugin/plugin_catalog.cpp)
target_include_directories(backlane_plugin_catalog PUBLIC include)
target_compile_definitions(
    backlane_plugin_catalog PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_catalog PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_plugin_catalog PUBLIC backlane_plugin_compatibility backlane_plugin_package)

add_library(backlane_plugin_dependency_resolver STATIC src/plugin/plugin_dependency_resolver.cpp)
target_include_directories(backlane_plugin_dependency_resolver PUBLIC include)
target_compile_definitions(
    backlane_plugin_dependency_resolver PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_dependency_resolver PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_plugin_dependency_resolver PUBLIC backlane_plugin_catalog)

add_library(backlane_plugin_enablement STATIC src/plugin/plugin_enablement.cpp)
target_include_directories(backlane_plugin_enablement PUBLIC include)
target_compile_definitions(
    backlane_plugin_enablement PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_enablement PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_plugin_enablement
    PUBLIC backlane_plugin_catalog PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_plugin_native_dependency STATIC src/plugin/plugin_native_dependency.cpp)
target_include_directories(backlane_plugin_native_dependency PUBLIC include)
target_compile_definitions(
    backlane_plugin_native_dependency PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_native_dependency PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_plugin_native_dependency PUBLIC Psapi)

add_library(backlane_plugin_shadow STATIC
    src/plugin/plugin_shadow_store.cpp
    src/plugin/plugin_file_watcher.cpp
    src/plugin/plugin_config_watcher.cpp)
target_include_directories(backlane_plugin_shadow PUBLIC include)
target_compile_definitions(
    backlane_plugin_shadow PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_shadow PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_plugin_shadow PUBLIC backlane_plugin_catalog backlane_plugin_native_dependency)

add_library(backlane_plugin_runtime STATIC
    src/plugin/ipc_registry.cpp
    src/plugin/plugin_scope.cpp
    src/plugin/plugin_runtime.cpp)
target_include_directories(backlane_plugin_runtime PUBLIC include)
target_compile_definitions(
    backlane_plugin_runtime PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_runtime PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_mcp_service STATIC src/services/mcp_service.cpp)
target_include_directories(backlane_mcp_service PUBLIC include)
target_compile_definitions(backlane_mcp_service PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_mcp_service PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_mcp_service PUBLIC backlane_plugin_runtime nlohmann_json::nlohmann_json advapi32)

add_library(backlane_ui_resources STATIC
    src/ui/input_service.cpp
    src/ui/ui_resource_decoder.cpp
    src/ui/ui_resource_registry.cpp)
target_include_directories(backlane_ui_resources PUBLIC include)
target_compile_definitions(
    backlane_ui_resources PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ui_resources PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_ui_resources PUBLIC backlane_plugin_runtime ole32 shell32)

add_library(backlane_hook_manager STATIC src/hook/hook_manager.cpp)
target_include_directories(backlane_hook_manager PUBLIC include)
target_compile_definitions(
    backlane_hook_manager PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_hook_manager PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_hook_manager PUBLIC backlane_plugin_runtime)

add_library(backlane_ui_service STATIC src/ui/ui_service_registry.cpp)
target_include_directories(backlane_ui_service PUBLIC include)
target_compile_definitions(
    backlane_ui_service PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_ui_service PRIVATE /W4 /permissive- /EHsc)

add_library(backlane_platform_ui_model STATIC src/ui/platform_ui_model.cpp)
target_include_directories(backlane_platform_ui_model PUBLIC include)
target_compile_definitions(
    backlane_platform_ui_model PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_platform_ui_model PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_platform_ui_model PUBLIC backlane_plugin_dependency_resolver
    backlane_plugin_enablement backlane_repository_coordinator)

add_library(backlane_platform_settings STATIC src/ui/platform_settings.cpp)
target_include_directories(backlane_platform_settings PUBLIC include)
target_compile_definitions(
    backlane_platform_settings PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_platform_settings PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_platform_settings PUBLIC backlane_reliable_storage
    PRIVATE nlohmann_json::nlohmann_json)

# Theme layout geometry and parsing. It has no ImGui or D3D dependency so the
# launcher, the in-game shell and the standalone verification can share it.
add_library(backlane_platform_ui_layout STATIC src/ui/platform_ui_layout.cpp)
target_include_directories(backlane_platform_ui_layout PUBLIC include)
target_compile_definitions(
    backlane_platform_ui_layout PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_platform_ui_layout PRIVATE /W4 /permissive- /EHsc)

# First-launch notice: Markdown parser shared by the host and the preview.
add_library(backlane_platform_notice STATIC src/ui/platform_notice.cpp)
target_include_directories(backlane_platform_notice PUBLIC include)
target_compile_definitions(
    backlane_platform_notice PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_platform_notice PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_platform_notice PRIVATE winhttp)
target_link_libraries(
    backlane_platform_ui_layout PRIVATE nlohmann_json::nlohmann_json)

add_library(backlane_minhook_backend STATIC src/hook/minhook_backend.cpp)
target_include_directories(backlane_minhook_backend PUBLIC include)
target_compile_definitions(
    backlane_minhook_backend PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_minhook_backend PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_minhook_backend PUBLIC backlane_hook_manager minhook)

add_library(backlane_scoped_platform STATIC src/plugin/scoped_platform_services.cpp)
target_include_directories(backlane_scoped_platform PUBLIC include)
target_compile_definitions(
    backlane_scoped_platform PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_scoped_platform PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_scoped_platform
    PUBLIC backlane_internal_memory_services backlane_reliable_storage backlane_minhook_backend
    backlane_signature_updater backlane_web_server
    PRIVATE nlohmann_json::nlohmann_json nlohmann_json_schema_validator::validator)

add_library(backlane_service_graph STATIC src/runtime/service_graph.cpp)
target_include_directories(backlane_service_graph PUBLIC include)
target_compile_definitions(
    backlane_service_graph PUBLIC UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_service_graph PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(
    backlane_runtime_kernel PUBLIC backlane_service_graph backlane_runtime_dispatchers)

if(CMAKE_VERSION VERSION_GREATER_EQUAL "3.26")
    set(BACKLANE_COPY_DIR_CMD copy_directory_if_different)
else()
    set(BACKLANE_COPY_DIR_CMD copy_directory)
endif()

set(BACKLANE_STAGED_PROFILE_DIRECTORY
    "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Backlane/profiles")
add_custom_target(backlane_stage_profiles ALL
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/profiles"
            "${BACKLANE_STAGED_PROFILE_DIRECTORY}"
    COMMENT "Synchronizing bundled Profiles"
    VERBATIM)

# Compile plugin_manager.cpp once and share across backlane_core, backlane_test_host,
# backlane-platform-preview, and backlane_ui_overlay_fixture (TLS-free for manual-mapped Core).
add_library(backlane_plugin_manager STATIC src/plugin/plugin_manager.cpp)
target_include_directories(backlane_plugin_manager PRIVATE include)
target_compile_definitions(backlane_plugin_manager PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_plugin_manager PRIVATE /W4 /permissive- /EHsc /utf-8)
target_link_libraries(backlane_plugin_manager PUBLIC
    ue5mem_core backlane_plugin_shadow backlane_plugin_dependency_resolver backlane_plugin_enablement
    backlane_adapter_services backlane_plugin_runtime
    backlane_structured_logger backlane_scoped_platform backlane_ui_resources backlane_mcp_service
    backlane_i18n backlane_plugin_profile nlohmann_json::nlohmann_json)

add_library(backlane_core SHARED
    src/runtime/core_main.cpp
    src/runtime/manual_map_exception.cpp
    src/ui/platform_host.cpp
    "${PLATFORM_UI_RESOURCES_RC}"
    src/render/dx12/embedded_bridge.cpp

    src/render/dx12/embedded_discovery.cpp
    src/render/dx12/embedded_input.cpp
    src/render/dx12/embedded_renderer.cpp
    src/render/dx12/embedded_ui_resource_render_backend.cpp
    src/ui/embedded_ui.cpp
)
set_target_properties(backlane_core PROPERTIES
    OUTPUT_NAME "Backlane.Core"
    PREFIX ""
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/Backlane"
    LIBRARY_OUTPUT_DIRECTORY "${CMAKE_LIBRARY_OUTPUT_DIRECTORY}/Backlane")
target_include_directories(backlane_core PRIVATE include src "${GENERATED_DIR}")
target_compile_definitions(backlane_core PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_core PRIVATE /W4 /permissive- /EHsc)

# The Core is manually mapped and cannot use MSVC's loader-managed TLS slot for
# function-local static guards. These targets initialize their process-scoped
# local statics on the lifecycle thread before publishing concurrent services.
set(BACKLANE_MANUAL_MAP_TLS_FREE_TARGETS
    backlane_telemetry
    backlane_blake3
    backlane_pak_mod_catalog
    backlane_memory_files
    backlane_core
    backlane_plugin_manager
    backlane_i18n
    backlane_adapter_services
    backlane_imgui
    backlane_ue5_profile_runtime
    backlane_pak_mod_runtime
    backlane_plugin_manifest
    backlane_plugin_profile
    backlane_platform_notice
    backlane_reliable_storage
    backlane_repository_configuration
    backlane_repository_index
    backlane_repository_policy
    backlane_service_graph
    backlane_web_server
    backlane_mcp_service
    nlohmann_json_schema_validator)
foreach(target IN LISTS BACKLANE_MANUAL_MAP_TLS_FREE_TARGETS)
    target_compile_options(${target} PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/Zc:threadSafeInit->)
endforeach()
target_link_libraries(
    backlane_core PRIVATE
    bcrypt d3dcompiler
    backlane_telemetry
    ue5mem_core backlane_runtime_kernel backlane_imgui backlane_minhook_backend backlane_ui_service
    backlane_platform_ui_model
    backlane_platform_settings
    backlane_platform_ui_layout
    backlane_platform_notice
    backlane_plugin_manager
    backlane_scoped_platform
    backlane_plugin_shadow backlane_plugin_dependency_resolver backlane_plugin_enablement
    backlane_ue5_profile_runtime
    backlane_pak_mod_runtime
    backlane_websocket_server
    backlane_web_server
    backlane_repository_coordinator
    backlane_crash_reporter
    backlane_structured_logger backlane_ui_resources backlane_i18n backlane_plugin_profile backlane_mcp_service
    nlohmann_json::nlohmann_json)
add_dependencies(backlane_core backlane_stage_profiles)
add_custom_command(TARGET backlane_core POST_BUILD
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_SOURCE_DIR}/CONTACT"
            "$<TARGET_FILE_DIR:backlane_core>/CONTACT"
    COMMAND "${CMAKE_COMMAND}"
            "-DBACKLANE_RUNTIME_ROOT=$<TARGET_FILE_DIR:backlane_core>"
            -P "${CMAKE_SOURCE_DIR}/cmake/initialize_runtime_config.cmake"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_SOURCE_DIR}/config/repository.json"
            "$<TARGET_FILE_DIR:backlane_core>/repository.json"
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different
            "${CMAKE_SOURCE_DIR}/config/plugin-repositories.json"
            "$<TARGET_FILE_DIR:backlane_core>/plugin-repositories.json"
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/locales/host"
            "$<TARGET_FILE_DIR:backlane_core>/locales/host"
    # The notice text ships as content, not as a compiled string.
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/notices"
            "$<TARGET_FILE_DIR:backlane_core>/notices"
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/assets/fonts"
            "$<TARGET_FILE_DIR:backlane_core>/assets/fonts"
    # Theme artwork and presets ship with the runtime too: the preview fixture
    # deploys them and the injected host resolves the same entry points.
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/assets/images"
            "$<TARGET_FILE_DIR:backlane_core>/assets/images"
    COMMAND "${CMAKE_COMMAND}" -E ${BACKLANE_COPY_DIR_CMD}
            "${CMAKE_SOURCE_DIR}/config/themes"
            "$<TARGET_FILE_DIR:backlane_core>/config/themes")

add_library(dwmapi SHARED
    src/bootstrap/dwmapi/proxy_main.cpp
    "${PROXY_CPP}"
    "${PROXY_ASM}"
    "${PROXY_DEF}"
)
set_target_properties(dwmapi PROPERTIES
    OUTPUT_NAME dwmapi
    ARCHIVE_OUTPUT_NAME backlane_dwmapi
    PREFIX "")
target_include_directories(dwmapi PRIVATE include "${GENERATED_DIR}")
target_compile_definitions(dwmapi PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(dwmapi PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/W4 /permissive- /EHsc>)
target_link_libraries(dwmapi PRIVATE backlane_bootstrap_client backlane_runtime_launch)
add_dependencies(dwmapi backlane_core)

add_executable(backlane_cli apps/cli/main.cpp)
set_target_properties(backlane_cli PROPERTIES OUTPUT_NAME "backlane-cli")
target_compile_definitions(backlane_cli PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_cli PRIVATE /W4 /permissive- /EHsc)

add_executable(backlane_inspect apps/cli/inspect_main.cpp)
set_target_properties(backlane_inspect PROPERTIES OUTPUT_NAME "backlane-inspect")
target_compile_definitions(backlane_inspect PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_inspect PRIVATE /W4 /permissive- /EHsc)

add_executable(backlane-profile apps/profile_tool/main.cpp)
target_include_directories(backlane-profile PRIVATE include)
target_compile_definitions(
    backlane-profile PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane-profile PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane-profile PRIVATE backlane_build_profile)

add_executable(backlane-plugin apps/plugin_tool/main.cpp)
set_target_properties(backlane-plugin PROPERTIES OUTPUT_NAME "backlane-plugin")
target_include_directories(backlane-plugin PRIVATE include)
target_compile_definitions(backlane-plugin PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane-plugin PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane-plugin PRIVATE
    backlane_plugin_manifest backlane_plugin_package backlane_artifact_bundle bcrypt)

add_executable(backlane_abi_snapshot apps/abi_snapshot/main.cpp)
set_target_properties(backlane_abi_snapshot PROPERTIES OUTPUT_NAME "backlane-abi-snapshot")
target_link_libraries(backlane_abi_snapshot PRIVATE Backlane::sdk)
target_compile_options(backlane_abi_snapshot PRIVATE /W4 /permissive- /EHsc)

# Attaches the runtime core to a game that is already running. It shares the mapper the launcher uses,
# so the attach it performs is the same one the launcher's live-attach mode performs.
add_executable(backlane_injector apps/injector/main.cpp)
set_target_properties(backlane_injector PROPERTIES OUTPUT_NAME "backlane-inject")
target_include_directories(backlane_injector PRIVATE include)
target_compile_definitions(backlane_injector PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_injector PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_injector PRIVATE backlane_manual_map)

add_executable(backlane_test_host apps/test_host/main.cpp)
set_target_properties(backlane_test_host PROPERTIES OUTPUT_NAME "backlane-test-host")
target_include_directories(backlane_test_host PRIVATE include)
target_compile_definitions(backlane_test_host PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_test_host PRIVATE /W4 /permissive- /EHsc)
target_link_libraries(backlane_test_host PRIVATE
    backlane_plugin_manager Psapi)

if(BACKLANE_BUILD_TEST_FIXTURES)
    enable_testing()
    add_executable(backlane_launcher_mod_list_fixture apps/launcher/tests/mod_list_test.cpp)
    target_compile_options(backlane_launcher_mod_list_fixture PRIVATE /W4 /permissive- /EHsc)
    target_link_libraries(backlane_launcher_mod_list_fixture PRIVATE backlane_imgui)
    add_test(NAME launcher_mod_list_scrollbar COMMAND backlane_launcher_mod_list_fixture)
    add_executable(backlane_ue5_assets_fixture
        apps/test_host/ue5_assets_fixture.cpp apps/test_host/ue5_assets_c_fixture.c)
    target_link_libraries(backlane_ue5_assets_fixture PRIVATE backlane_adapter_services Backlane::sdk)
    target_compile_options(backlane_ue5_assets_fixture PRIVATE /W4 /utf-8)
    target_compile_options(backlane_ue5_assets_fixture PRIVATE $<$<COMPILE_LANGUAGE:CXX>:/EHsc>)
    add_test(NAME ue5_assets_contract COMMAND backlane_ue5_assets_fixture
        "${CMAKE_SOURCE_DIR}/.temp/fixtures/ue5-contract.profile.json")
    backlane_add_plugin(backlane_test_hook_lifecycle_plugin NO_RELEASE
        SOURCES apps/test_host/hook_lifecycle_fixture_plugin.cpp
        MANIFEST apps/test_host/hook_lifecycle_fixture_manifest.json
        PACKAGE_NAME HookLifecycleFixture
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/fixtures/HookLifecycleFixture")
    add_dependencies(backlane_test_host backlane_test_hook_lifecycle_plugin)
    add_test(NAME plugin_hook_stop_order
        COMMAND backlane_test_host --hook-stop-order-fixture --plugin
            "$<TARGET_FILE_DIR:backlane_test_hook_lifecycle_plugin>")
    add_test(NAME plugin_enablement_drain
        COMMAND backlane_test_host --enablement-drain-fixture --plugin
            "$<TARGET_FILE_DIR:backlane_test_hook_lifecycle_plugin>")
    add_executable(backlane_profile_compatibility_fixture apps/test_host/profile_compatibility_fixture.cpp)
    target_link_libraries(backlane_profile_compatibility_fixture PRIVATE backlane_symbol_resolver nlohmann_json::nlohmann_json)
    target_compile_options(backlane_profile_compatibility_fixture PRIVATE /W4 /permissive- /EHsc /utf-8)
    add_test(NAME profile_compatibility COMMAND backlane_profile_compatibility_fixture
        "${CMAKE_SOURCE_DIR}/.temp/fixtures/ue5-contract.profile.json")
    add_executable(backlane_d3d12_interop_fixture
        apps/render_fixture/d3d12_interop_fixture.cpp)
    target_include_directories(backlane_d3d12_interop_fixture PRIVATE include src)
    target_compile_definitions(backlane_d3d12_interop_fixture PRIVATE
        UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(backlane_d3d12_interop_fixture PRIVATE /W4 /permissive- /EHsc)
    target_link_libraries(backlane_d3d12_interop_fixture PRIVATE d3d12 dxgi user32)
    add_test(NAME d3d12_interop COMMAND backlane_d3d12_interop_fixture)
    add_executable(backlane-platform-preview WIN32 apps/platform_preview/main.cpp
        src/ui/platform_host.cpp
        "${PLATFORM_UI_RESOURCES_RC}")
    set_target_properties(backlane-platform-preview PROPERTIES
        OUTPUT_NAME "backlane-platform-preview")
    target_include_directories(backlane-platform-preview PRIVATE include src "${GENERATED_DIR}" "")
    target_compile_definitions(backlane-platform-preview PRIVATE
        UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    target_compile_options(backlane-platform-preview PRIVATE /W4 /permissive- /EHsc /utf-8)
    target_link_libraries(
        backlane-platform-preview PRIVATE
        backlane_plugin_manager backlane_imgui
        backlane_platform_ui_model backlane_platform_settings backlane_platform_ui_layout
        backlane_platform_notice ole32 shell32 comdlg32)
    add_dependencies(backlane-platform-preview backlane_stage_profiles)
endif()

include("${CMAKE_CURRENT_SOURCE_DIR}/cmake/launcher_archive.cmake")

add_executable(backlane_launcher WIN32
    apps/launcher/main.cpp
    apps/launcher/BacklaneLauncher.manifest
    "${LAUNCHER_RESOURCES_RC}")
set_target_properties(backlane_launcher PROPERTIES OUTPUT_NAME "BacklaneLauncher")
target_link_libraries(backlane_launcher PRIVATE winhttp backlane_launcher_archive)
target_link_libraries(backlane_launcher PRIVATE nlohmann_json::nlohmann_json backlane_pak_mod_catalog)
target_link_libraries(backlane_launcher PRIVATE advapi32)
# The launcher carries a few user-facing strings inline; /utf-8 keeps them valid.
target_compile_options(backlane_launcher PRIVATE /utf-8)
target_include_directories(backlane_launcher PRIVATE include)
target_compile_definitions(
    backlane_launcher PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
target_compile_options(backlane_launcher PRIVATE /W4 /permissive- /EHsc)
target_link_options(backlane_launcher PRIVATE /MANIFESTUAC:NO /DELAYLOAD:dwmapi.dll)
target_link_libraries(backlane_launcher PRIVATE
    backlane_telemetry
    backlane_config backlane_imgui backlane_launcher_configuration backlane_launcher_proxy
    backlane_launcher_release backlane_manual_map
    backlane_platform_notice backlane_platform_settings backlane_platform_ui_layout
    backlane_runtime_launch backlane_ui_resources
    ole32 shell32 delayimp dcomp)
# The runtime payload the launcher is installed with is complete without a plugin hook, so the launcher
# depends only on the pieces it actually loads.
add_dependencies(backlane_launcher dwmapi backlane_core)

option(BACKLANE_BUILD_SDK_EXAMPLES "Build the Backlane 1.0 SDK example plugins" ON)
option(BACKLANE_BUILD_BUILTIN_PLUGINS "Build Backlane bundled plugins" ON)
# Developer test plugin packages are neither built nor installed unless asked for. They
# install through the TestPlugins component alone, which no release component stages
# (`tools/package_release.ps1` installs GameRuntime, SDK and Tools), and building them
# would cost time on every default build. `build.cmd testplugins` turns both on.
option(BACKLANE_BUILD_TEST_PLUGINS
    "Build and install the developer test plugin packages" OFF)
set(BACKLANE_PLATFORM_PREVIEW_STAGE_COMMANDS
    COMMAND "${CMAKE_COMMAND}" -E make_directory
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/locales/host"
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane/locales/host"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/notices"
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane/notices"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets/fonts"
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane/assets/fonts"
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/assets/images"
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane/assets/images")

# Theme presets are shipped content, so the whole directory is deployed exactly
# like locales and artwork. `layout.json` is deliberately absent from the source
# directory: it is the shared document the running build creates the first time a
# background is changed, and it lives in the deployed tree only.
list(APPEND BACKLANE_PLATFORM_PREVIEW_STAGE_COMMANDS
    COMMAND "${CMAKE_COMMAND}" -E copy_directory
            "${CMAKE_SOURCE_DIR}/config/themes"
            "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane/config/themes")

if(BACKLANE_BUILD_SDK_EXAMPLES)
    # SDK examples ship as source packages, without installing runtime plugins.
    backlane_add_plugin(backlane_example_hello_ui C_ONLY NO_RELEASE
        SOURCES examples/hello_ui/plugin.c
        MANIFEST examples/hello_ui/manifest.json
        PACKAGE_NAME HelloUi
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/sdk-examples/HelloUi")
    backlane_add_plugin(backlane_example_tick_counter NO_RELEASE
        SOURCES examples/tick_counter/plugin.cpp
        MANIFEST examples/tick_counter/manifest.json
        PACKAGE_NAME TickCounter
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/sdk-examples/TickCounter")
    backlane_add_plugin(backlane_example_reliable_config NO_RELEASE
        SOURCES examples/reliable_config/plugin.cpp
        MANIFEST examples/reliable_config/manifest.json
        PACKAGE_NAME ReliableConfig
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/sdk-examples/ReliableConfig")
    foreach(example_target IN ITEMS backlane_example_hello_ui backlane_example_tick_counter
            backlane_example_reliable_config)
        target_compile_definitions(${example_target} PRIVATE UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
    endforeach()
endif()

if(BACKLANE_BUILD_BUILTIN_PLUGINS)
    backlane_add_plugin(backlane_builtin_dll_loader
        SOURCES plugins/DllLoader/plugin.cpp
        MANIFEST plugins/DllLoader/manifest.json
        PACKAGE_NAME DllLoader
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/builtin-plugins/DllLoader")
    target_link_libraries(backlane_builtin_dll_loader PRIVATE nlohmann_json::nlohmann_json)
    backlane_add_plugin(backlane_builtin_memory_dump
        SOURCES plugins/MemoryDump/plugin.cpp
        MANIFEST plugins/MemoryDump/manifest.json
        PACKAGE_NAME MemoryDump
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/builtin-plugins/MemoryDump")
    target_compile_options(backlane_builtin_memory_dump PRIVATE /utf-8)
    backlane_add_plugin(backlane_builtin_aes_keys
        SOURCES plugins/AesKeys/plugin.cpp plugins/AesKeys/catalog.cpp plugins/AesKeys/native_keys.cpp plugins/AesKeys/saved_keys.cpp
        MANIFEST plugins/AesKeys/manifest.json
        PACKAGE_NAME AesKeys
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/builtin-plugins/AesKeys")
    target_compile_options(backlane_builtin_aes_keys PRIVATE /utf-8 /W4 /permissive- /EHsc)
    target_link_libraries(backlane_builtin_aes_keys PRIVATE bcrypt)
    backlane_add_plugin(backlane_builtin_status_bar
        SOURCES plugins/StatusBar/plugin.cpp
        MANIFEST plugins/StatusBar/manifest.json
        PACKAGE_NAME StatusBar
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/builtin-plugins/StatusBar")
    target_compile_options(backlane_builtin_status_bar PRIVATE /utf-8)
    target_link_libraries(backlane_builtin_status_bar PRIVATE pdh)
    # Retain the complete target for development; omit the package while SP Mod
    # integration is paused. NO_RELEASE also excludes it from platform preview.
    backlane_add_plugin(backlane_builtin_mod_manager NO_RELEASE
        SOURCES plugins/ModManager/plugin.cpp
        MANIFEST plugins/ModManager/manifest.json
        PACKAGE_NAME ModManager
        OUTPUT_DIRECTORY "${CMAKE_RUNTIME_OUTPUT_DIRECTORY}/builtin-plugins/ModManager")
    target_compile_options(backlane_builtin_mod_manager PRIVATE /utf-8)
    target_link_libraries(backlane_builtin_mod_manager PRIVATE nlohmann_json::nlohmann_json)
    if(BACKLANE_BUILD_TEST_FIXTURES)
        add_executable(backlane_status_bar_fixture plugins/StatusBar/tests.cpp)
        target_link_libraries(backlane_status_bar_fixture PRIVATE Backlane::sdk pdh)
        target_compile_definitions(backlane_status_bar_fixture PRIVATE
            UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(backlane_status_bar_fixture PRIVATE /utf-8 /W4 /EHsc)
        add_test(NAME status_bar_window_overlay_and_localization
            COMMAND backlane_status_bar_fixture)
        add_test(NAME status_bar_localization_catalog
            COMMAND pwsh -NoProfile -File
                "${CMAKE_CURRENT_SOURCE_DIR}/tools/check_plugin_i18n.ps1" -Plugin StatusBar)
        add_executable(backlane_ui_overlay_fixture
            apps/test_host/ui_overlay_fixture.cpp)
        target_include_directories(backlane_ui_overlay_fixture PRIVATE include)
        target_compile_definitions(backlane_ui_overlay_fixture PRIVATE
            UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(backlane_ui_overlay_fixture PRIVATE /utf-8 /W4 /permissive- /EHsc)
        target_link_libraries(backlane_ui_overlay_fixture PRIVATE
            backlane_plugin_manager)
        add_dependencies(backlane_ui_overlay_fixture backlane_builtin_status_bar)
        add_test(NAME status_bar_real_host_overlay
            COMMAND backlane_ui_overlay_fixture "$<TARGET_FILE_DIR:backlane_builtin_status_bar>")
    endif()

    set(BACKLANE_BUILTIN_PLUGIN_TARGETS
        backlane_builtin_dll_loader
        backlane_builtin_memory_dump
        backlane_builtin_aes_keys
        backlane_builtin_status_bar
        backlane_builtin_mod_manager)

    foreach(builtin_target IN LISTS BACKLANE_BUILTIN_PLUGIN_TARGETS)
        target_include_directories(${builtin_target} PRIVATE "${CMAKE_SOURCE_DIR}")
        target_compile_definitions(${builtin_target} PRIVATE
            UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        if(MSVC)
            target_compile_options(${builtin_target} PRIVATE /utf-8)
        endif()
    endforeach()
    if(MSVC AND BACKLANE_ENABLE_PLUGIN_PCH)
        # Shared precompiled headers for in-tree builtin plugins (omitting <windows.h>
        # so plugins that include <winsock2.h> first never hit header ordering conflicts).
        set(BACKLANE_PLUGIN_PCH_STUB "${GENERATED_DIR}/backlane_plugin_pch_stub.cpp")
        if(NOT EXISTS "${BACKLANE_PLUGIN_PCH_STUB}")
            file(WRITE "${BACKLANE_PLUGIN_PCH_STUB}" "namespace { int backlane_pch_stub = 0; }\n")
        endif()
        add_library(backlane_pch_plugin_std STATIC "${BACKLANE_PLUGIN_PCH_STUB}")
        target_link_libraries(backlane_pch_plugin_std PRIVATE Backlane::sdk)
        target_include_directories(backlane_pch_plugin_std PRIVATE "${CMAKE_SOURCE_DIR}")
        target_compile_definitions(backlane_pch_plugin_std PRIVATE
            UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(backlane_pch_plugin_std PRIVATE /W4 /permissive- /EHsc /utf-8)
        target_precompile_headers(backlane_pch_plugin_std PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:<algorithm>>
            $<$<COMPILE_LANGUAGE:CXX>:<array>>
            $<$<COMPILE_LANGUAGE:CXX>:<atomic>>
            $<$<COMPILE_LANGUAGE:CXX>:<chrono>>
            $<$<COMPILE_LANGUAGE:CXX>:<cstdint>>
            $<$<COMPILE_LANGUAGE:CXX>:<cstring>>
            $<$<COMPILE_LANGUAGE:CXX>:<filesystem>>
            $<$<COMPILE_LANGUAGE:CXX>:<map>>
            $<$<COMPILE_LANGUAGE:CXX>:<memory>>
            $<$<COMPILE_LANGUAGE:CXX>:<mutex>>
            $<$<COMPILE_LANGUAGE:CXX>:<optional>>
            $<$<COMPILE_LANGUAGE:CXX>:<set>>
            $<$<COMPILE_LANGUAGE:CXX>:<string>>
            $<$<COMPILE_LANGUAGE:CXX>:<string_view>>
            $<$<COMPILE_LANGUAGE:CXX>:<unordered_map>>
            $<$<COMPILE_LANGUAGE:CXX>:<unordered_set>>
            $<$<COMPILE_LANGUAGE:CXX>:<vector>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/cpp.hpp>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/localization.hpp>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/profile.hpp>>)

        add_library(backlane_pch_plugin_json STATIC "${BACKLANE_PLUGIN_PCH_STUB}")
        target_link_libraries(backlane_pch_plugin_json PRIVATE Backlane::sdk nlohmann_json::nlohmann_json)
        target_include_directories(backlane_pch_plugin_json PRIVATE "${CMAKE_SOURCE_DIR}")
        target_compile_definitions(backlane_pch_plugin_json PRIVATE
            UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)
        target_compile_options(backlane_pch_plugin_json PRIVATE /W4 /permissive- /EHsc /utf-8)
        target_precompile_headers(backlane_pch_plugin_json PRIVATE
            $<$<COMPILE_LANGUAGE:CXX>:<algorithm>>
            $<$<COMPILE_LANGUAGE:CXX>:<array>>
            $<$<COMPILE_LANGUAGE:CXX>:<atomic>>
            $<$<COMPILE_LANGUAGE:CXX>:<chrono>>
            $<$<COMPILE_LANGUAGE:CXX>:<cstdint>>
            $<$<COMPILE_LANGUAGE:CXX>:<cstring>>
            $<$<COMPILE_LANGUAGE:CXX>:<filesystem>>
            $<$<COMPILE_LANGUAGE:CXX>:<map>>
            $<$<COMPILE_LANGUAGE:CXX>:<memory>>
            $<$<COMPILE_LANGUAGE:CXX>:<mutex>>
            $<$<COMPILE_LANGUAGE:CXX>:<optional>>
            $<$<COMPILE_LANGUAGE:CXX>:<set>>
            $<$<COMPILE_LANGUAGE:CXX>:<string>>
            $<$<COMPILE_LANGUAGE:CXX>:<string_view>>
            $<$<COMPILE_LANGUAGE:CXX>:<unordered_map>>
            $<$<COMPILE_LANGUAGE:CXX>:<unordered_set>>
            $<$<COMPILE_LANGUAGE:CXX>:<vector>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/cpp.hpp>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/localization.hpp>>
            $<$<COMPILE_LANGUAGE:CXX>:<backlane/sdk/profile.hpp>>
            $<$<COMPILE_LANGUAGE:CXX>:<nlohmann/json.hpp>>)

        foreach(builtin_target IN LISTS BACKLANE_BUILTIN_PLUGIN_TARGETS)
            # Skip jelly (uses /Zc:threadSafeInit- and custom compile definitions).
            if(builtin_target STREQUAL "backlane_builtin_jelly")
                continue()
            endif()
            get_target_property(builtin_links ${builtin_target} LINK_LIBRARIES)
            if(builtin_links MATCHES "nlohmann_json")
                target_precompile_headers(${builtin_target} REUSE_FROM backlane_pch_plugin_json)
            else()
                target_precompile_headers(${builtin_target} REUSE_FROM backlane_pch_plugin_std)
            endif()
        endforeach()
    endif()
    add_dependencies(backlane_test_host ${BACKLANE_BUILTIN_PLUGIN_TARGETS})
endif()

if(TARGET backlane-platform-preview)
    # Use the package metadata owned by the installation rules. NO_RELEASE examples
    # and TestPlugins do not belong to the GameRuntime preview.
    get_property(preview_candidates GLOBAL PROPERTY BACKLANE_RELEASE_PLUGIN_TARGETS)
    set(BACKLANE_PREVIEW_PACKAGE_NAMES)
    set(BACKLANE_PREVIEW_PACKAGE_COMMANDS "")
    set(preview_plugin_targets)
    foreach(preview_plugin IN LISTS preview_candidates)
        get_target_property(preview_component ${preview_plugin} BACKLANE_PACKAGE_INSTALL_COMPONENT)
        if(NOT preview_component STREQUAL "GameRuntime")
            continue()
        endif()
        list(APPEND preview_plugin_targets ${preview_plugin})
        get_target_property(preview_name ${preview_plugin} BACKLANE_PACKAGE_NAME)
        get_target_property(preview_manifest ${preview_plugin} BACKLANE_PACKAGE_MANIFEST)
        get_target_property(preview_resources ${preview_plugin} BACKLANE_PACKAGE_RESOURCE_DIRECTORIES)
        get_target_property(preview_bundled_targets ${preview_plugin} BACKLANE_PACKAGE_BUNDLED_TARGETS)
        get_filename_component(preview_source "${preview_manifest}" DIRECTORY)
        list(APPEND BACKLANE_PREVIEW_PACKAGE_NAMES "${preview_name}")
        string(APPEND BACKLANE_PREVIEW_PACKAGE_COMMANDS
            "file(COPY_FILE [==[$<TARGET_FILE:${preview_plugin}>]==] \"\${preview_plugins}/${preview_name}/plugin.dll\" ONLY_IF_DIFFERENT)\n"
            "file(COPY_FILE [==[${preview_manifest}]==] \"\${preview_plugins}/${preview_name}/manifest.json\" ONLY_IF_DIFFERENT)\n")
        foreach(preview_resource IN LISTS preview_resources)
            string(APPEND BACKLANE_PREVIEW_PACKAGE_COMMANDS
                "file(COPY [==[${preview_source}/${preview_resource}]==] DESTINATION \"\${preview_plugins}/${preview_name}\")\n")
        endforeach()
        foreach(preview_bundled_target IN LISTS preview_bundled_targets)
            string(APPEND BACKLANE_PREVIEW_PACKAGE_COMMANDS
                "file(COPY_FILE [==[$<TARGET_FILE:${preview_bundled_target}>]==] \"\${preview_plugins}/${preview_name}/$<TARGET_FILE_NAME:${preview_bundled_target}>\" ONLY_IF_DIFFERENT)\n")
        endforeach()
    endforeach()
    configure_file(cmake/stage_platform_preview.cmake.in
        "${GENERATED_DIR}/stage_platform_preview.cmake.in" @ONLY)
    file(GENERATE OUTPUT "${GENERATED_DIR}/stage_platform_preview-$<CONFIG>.cmake"
        INPUT "${GENERATED_DIR}/stage_platform_preview.cmake.in")
    # A custom target also runs when only JSON/assets changed or the executable is
    # already current; POST_BUILD alone leaves those resources stale.
    add_custom_target(backlane_stage_platform_preview
        COMMAND "${CMAKE_COMMAND}" -E make_directory
                "$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane"
        COMMAND "${CMAKE_COMMAND}"
                "-DBACKLANE_PREVIEW_ROOT=$<TARGET_FILE_DIR:backlane-platform-preview>/Backlane"
                -P "${GENERATED_DIR}/stage_platform_preview-$<CONFIG>.cmake"
        ${BACKLANE_PLATFORM_PREVIEW_STAGE_COMMANDS}
        DEPENDS ${preview_plugin_targets}
        VERBATIM)
    add_dependencies(backlane-platform-preview backlane_stage_platform_preview)
endif()

set(BACKLANE_RELEASE_PE_TARGETS
    dwmapi backlane_core backlane_launcher
    backlane-plugin backlane_abi_snapshot backlane_test_host
    backlane-profile backlane_cli backlane_inspect backlane_injector)
get_property(BACKLANE_RELEASE_PLUGIN_TARGETS GLOBAL PROPERTY BACKLANE_RELEASE_PLUGIN_TARGETS)
list(REMOVE_DUPLICATES BACKLANE_RELEASE_PLUGIN_TARGETS)
foreach(runtime_plugin_target IN LISTS BACKLANE_RELEASE_PLUGIN_TARGETS)
    if(TARGET ${runtime_plugin_target})
        list(APPEND BACKLANE_RELEASE_PE_TARGETS ${runtime_plugin_target})
    endif()
endforeach()
if(MSVC AND BACKLANE_BUILD_SYMBOLS)
    # Keep the CodeView record embedded in each published PE independent of the
    # build-machine directory. The full PDB remains in the Symbols component.
    foreach(release_target IN LISTS BACKLANE_RELEASE_PE_TARGETS)
        target_link_options(${release_target} PRIVATE
            "/PDBALTPATH:$<TARGET_PDB_FILE_NAME:${release_target}>")
    endforeach()
endif()

install(TARGETS dwmapi
    RUNTIME DESTINATION . COMPONENT GameRuntime
    LIBRARY DESTINATION . COMPONENT GameRuntime)
install(TARGETS backlane_launcher
    RUNTIME DESTINATION . COMPONENT GameRuntime)
install(TARGETS backlane_core
    RUNTIME DESTINATION Backlane COMPONENT GameRuntime
    LIBRARY DESTINATION Backlane COMPONENT GameRuntime)
# Plugin packages install themselves: `backlane_add_plugin` emits the package rules for
# `Backlane/plugins/<PackageName>` in the GameRuntime component, or in the opt-in
# TestPlugins component for TEST_PLUGIN packages, so a registered plugin cannot be
# missing from the runtime tree.
install(FILES CONTACT config/backlane.ini config/repository.json config/plugin-repositories.json
    DESTINATION Backlane COMPONENT GameRuntime)
install(DIRECTORY locales/host
    DESTINATION Backlane/locales COMPONENT GameRuntime)
install(DIRECTORY notices
    DESTINATION Backlane COMPONENT GameRuntime)
install(FILES assets/fonts/NotoSansCJKsc-Regular.ttf
    DESTINATION Backlane/assets/fonts COMPONENT GameRuntime)
# Theme artwork and presets ship with the package: the game runtime and the
# launcher both resolve `assets/images/...` and `config/themes/...` against the
# same `Backlane/` root. Users replace or extend these with their own files.
install(DIRECTORY assets/images/
    DESTINATION Backlane/assets/images COMPONENT GameRuntime)
# The category-name table the mods page shows and files category folders under. A user override
# lives in `Backlane/config/mod-groups.json`, so extending a name never edits the package.
install(DIRECTORY assets/mod-groups/
    DESTINATION Backlane/assets/mod-groups COMPONENT GameRuntime)
install(DIRECTORY config/themes/
    DESTINATION Backlane/config/themes COMPONENT GameRuntime)
install(DIRECTORY profiles/
    DESTINATION Backlane/profiles COMPONENT GameRuntime)
install(TARGETS backlane_cli backlane_inspect backlane-profile backlane-plugin backlane_abi_snapshot backlane_test_host
    backlane_injector
    RUNTIME DESTINATION . COMPONENT Tools)
# The layout editor is one offline HTML file: it needs no runtime, no network and
# no build step, so it ships as data next to the command line tools.
install(FILES tools/theme_layout_editor/index.html
    DESTINATION theme-editor COMPONENT Tools)
install(TARGETS backlane_sdk EXPORT BacklaneSDKTargets COMPONENT SDK)
install(EXPORT BacklaneSDKTargets
    FILE BacklaneSDKTargets.cmake
    NAMESPACE Backlane::
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/BacklaneSDK
    COMPONENT SDK)
install(DIRECTORY include/backlane/sdk/
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/backlane/sdk COMPONENT SDK
    PATTERN "version.h" EXCLUDE)
install(FILES "${BACKLANE_GENERATED_INSTALL_INCLUDE_DIR}/backlane/sdk/version.h"
    DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/backlane/sdk COMPONENT SDK)
install(FILES schemas/plugin-manifest.schema.json schemas/plugin-profile.schema.json schemas/build-profile.schema.json
    schemas/repository-config.schema.json
    schemas/repository-index.schema.json schemas/plugin-enablement.schema.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/backlane/schemas COMPONENT SDK)
install(FILES abi/backlane-sdk-v1-windows-x64.json
    DESTINATION ${CMAKE_INSTALL_DATADIR}/backlane/abi COMPONENT SDK)
set(BACKLANE_SDK_EXAMPLES_DESTINATION "${CMAKE_INSTALL_DATADIR}/backlane/examples")
install(FILES examples/CMakeLists.txt examples/README.md
    DESTINATION ${BACKLANE_SDK_EXAMPLES_DESTINATION} COMPONENT SDK)
install(FILES examples/hello_ui/plugin.c examples/hello_ui/manifest.json
    DESTINATION ${BACKLANE_SDK_EXAMPLES_DESTINATION}/hello_ui COMPONENT SDK)
install(DIRECTORY examples/hello_ui/locales
    DESTINATION ${BACKLANE_SDK_EXAMPLES_DESTINATION}/hello_ui COMPONENT SDK)
install(FILES examples/tick_counter/plugin.cpp examples/tick_counter/manifest.json
    DESTINATION ${BACKLANE_SDK_EXAMPLES_DESTINATION}/tick_counter COMPONENT SDK)
install(FILES examples/reliable_config/plugin.cpp examples/reliable_config/manifest.json
    DESTINATION ${BACKLANE_SDK_EXAMPLES_DESTINATION}/reliable_config COMPONENT SDK)
configure_package_config_file(
    cmake/sdk/BacklaneSDKConfig.cmake.in
    "${CMAKE_CURRENT_BINARY_DIR}/BacklaneSDKConfig.cmake"
    INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/BacklaneSDK)
write_basic_package_version_file(
    "${CMAKE_CURRENT_BINARY_DIR}/BacklaneSDKConfigVersion.cmake"
    VERSION ${PROJECT_VERSION}
    COMPATIBILITY SameMajorVersion)
install(FILES
    "${CMAKE_CURRENT_BINARY_DIR}/BacklaneSDKConfig.cmake"
    "${CMAKE_CURRENT_BINARY_DIR}/BacklaneSDKConfigVersion.cmake"
    cmake/sdk/BacklanePlugin.cmake
    DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/BacklaneSDK COMPONENT SDK)
set(BACKLANE_THIRD_PARTY_LICENSE_FILES
    third_party/licenses/imgui-LICENSE.txt
    third_party/licenses/minhook-LICENSE.txt
    third_party/licenses/blake3-LICENSE.txt
    third_party/licenses/miniz-LICENSE.txt
    third_party/licenses/nlohmann-json-LICENSE.txt
    third_party/licenses/json-schema-validator-LICENSE.txt
    third_party/licenses/noto-sans-cjk-LICENSE.txt
    third_party/licenses/libarchive-LICENSE.txt
    third_party/licenses/liblzma-LICENSE.txt
    third_party/licenses/zlib-LICENSE.txt)
set(BACKLANE_TOOLS_THIRD_PARTY_LICENSE_FILES
    third_party/licenses/imgui-LICENSE.txt
    third_party/licenses/minhook-LICENSE.txt
    third_party/licenses/blake3-LICENSE.txt
    third_party/licenses/miniz-LICENSE.txt
    third_party/licenses/nlohmann-json-LICENSE.txt
    third_party/licenses/json-schema-validator-LICENSE.txt)
set(BACKLANE_RELEASE_COMPONENTS GameRuntime SDK Tools)
if(BACKLANE_BUILD_SYMBOLS)
    list(APPEND BACKLANE_RELEASE_COMPONENTS Symbols)
endif()
foreach(backlane_release_component IN LISTS BACKLANE_RELEASE_COMPONENTS)
    install(FILES LICENSE NOTICE
        DESTINATION . COMPONENT ${backlane_release_component})
    if(backlane_release_component STREQUAL "Tools")
        install(FILES ${BACKLANE_TOOLS_THIRD_PARTY_LICENSE_FILES}
            DESTINATION third_party/licenses COMPONENT Tools)
    elseif(NOT backlane_release_component STREQUAL "SDK")
        install(FILES ${BACKLANE_THIRD_PARTY_LICENSE_FILES}
            DESTINATION third_party/licenses COMPONENT ${backlane_release_component})
    endif()
endforeach()
if(BACKLANE_BUILD_SYMBOLS)
    foreach(symbol_target IN LISTS BACKLANE_RELEASE_PE_TARGETS)
        install(FILES "$<TARGET_PDB_FILE:${symbol_target}>"
            DESTINATION symbols COMPONENT Symbols)
    endforeach()
endif()

if(BACKLANE_BUILD_TEST_FIXTURES AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/.temp/verification.cmake")
    include("${CMAKE_CURRENT_SOURCE_DIR}/.temp/verification.cmake")
endif()
