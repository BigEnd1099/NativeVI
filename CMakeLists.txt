cmake_minimum_required(VERSION 3.24)
project(NativeVI VERSION 0.2.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

if(NOT WIN32 OR NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "NativeVI targets Windows x64 only.")
endif()

# Enforce static CRT (/MT in Release, /MTd in Debug) across all targets
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

include(FetchContent)
include(CTest)

set(FETCHCONTENT_QUIET OFF)

FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        v1.91.8
    GIT_SHALLOW    TRUE
)

FetchContent_Declare(
    minhook
    GIT_REPOSITORY https://github.com/TsudaKageyu/minhook.git
    GIT_TAG        v1.3.4
    GIT_SHALLOW    TRUE
)

FetchContent_MakeAvailable(imgui minhook)

# Normalize common MSVC flags: /EHsc everywhere EXCEPT the isolated SEH boundary TU
function(nvi_apply_common_flags target_name)
    target_compile_features(${target_name} PUBLIC cxx_std_20)
    target_compile_definitions(${target_name} PRIVATE
        WIN32_LEAN_AND_MEAN
        NOMINMAX
        UNICODE
        _UNICODE
        _CRT_SECURE_NO_WARNINGS
    )
    if(MSVC)
        target_compile_options(${target_name} PRIVATE /EHsc /utf-8 /W4 /MP)
    endif()
endfunction()

# 1. ImGui static library (Win32 backend + core; DX12 HDR renderer is our own custom backend)
add_library(nvi_imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_win32.cpp
)
target_include_directories(nvi_imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_compile_definitions(nvi_imgui PUBLIC IMGUI_DISABLE_OBSOLETE_FUNCTIONS)
if(MSVC)
    target_compile_options(nvi_imgui PRIVATE /EHsc /utf-8 /W3 /MP)
endif()

# 2. Isolated /EHa SEH boundary static library (NO C++ destructors inside __try/__except)
add_library(nativevi_seh STATIC
    src/core/seh_boundary.cpp
)
target_include_directories(nativevi_seh PUBLIC include src)
target_compile_features(nativevi_seh PUBLIC cxx_std_20)
target_compile_definitions(nativevi_seh PRIVATE WIN32_LEAN_AND_MEAN NOMINMAX)
if(MSVC)
    target_compile_options(nativevi_seh PRIVATE /EHa /utf-8 /W4)
endif()

# 3. Common utilities (hash, paths, logger, ini, json, i18n, feature_registry)
add_library(nativevi_common STATIC
    src/common/hash.cpp
    src/common/paths.cpp
    src/common/logger.cpp
    src/common/ini_config.cpp
    src/common/simple_json.cpp
    src/common/i18n.cpp
    src/common/feature_registry.cpp
)
target_include_directories(nativevi_common PUBLIC include src)
nvi_apply_common_flags(nativevi_common)

# 4. Proxy DLLs (version.dll + xinput1_4.dll)
add_library(nativevi_proxy_version SHARED
    src/proxy/version_proxy.cpp
    src/proxy/version_proxy.def
)
set_target_properties(nativevi_proxy_version PROPERTIES OUTPUT_NAME "version" PREFIX "" SUFFIX ".dll")
target_include_directories(nativevi_proxy_version PRIVATE include src)
nvi_apply_common_flags(nativevi_proxy_version)

add_library(nativevi_proxy_xinput SHARED
    src/proxy/xinput_proxy.cpp
    src/proxy/xinput_proxy.def
)
set_target_properties(nativevi_proxy_xinput PROPERTIES OUTPUT_NAME "xinput1_4" PREFIX "" SUFFIX ".dll")
target_include_directories(nativevi_proxy_xinput PRIVATE include src)
nvi_apply_common_flags(nativevi_proxy_xinput)

# 5. Resident ASI Loader (owns MinHook detours + atomic in_flight hot-reload gate)
add_library(nativevi_loader SHARED
    src/loader/asi_loader.cpp
)
set_target_properties(nativevi_loader PROPERTIES OUTPUT_NAME "NativeVI" PREFIX "" SUFFIX ".asi")
target_include_directories(nativevi_loader PRIVATE include src ${minhook_SOURCE_DIR}/include)
target_link_libraries(nativevi_loader PRIVATE minhook)
nvi_apply_common_flags(nativevi_loader)

# 6. Hot-reloadable NativeVI Core DLL
add_library(nativevi_core SHARED
    src/core/core_main.cpp
    src/core/pe_scanner.cpp
    src/core/pattern_scanner.cpp
    src/core/native_invoker.cpp
    src/core/fiber_scheduler.cpp
    src/core/macro_engine.cpp
    src/core/online_guard.cpp
    src/core/plugin_manager.cpp
    src/data/catalog_loader.cpp
    src/input/input_manager.cpp
    src/render/d3d12_hdr_renderer.cpp
    src/render/dx12_overlay.cpp
    src/render/linear_ui.cpp
    src/render/theme.cpp
    src/modules/player_module.cpp
    src/modules/teleport_module.cpp
    src/modules/weapons_module.cpp
    src/modules/vehicle_spawn_module.cpp
    src/modules/vehicle_options_module.cpp
    src/modules/wardrobe_module.cpp
    src/modules/animations_module.cpp
    src/modules/peds_module.cpp
    src/modules/inspector_module.cpp
    src/modules/world_module.cpp
    src/modules/visuals_module.cpp
    src/modules/mission_module.cpp
    src/modules/creator_module.cpp
    src/modules/settings_module.cpp
)
set_target_properties(nativevi_core PROPERTIES OUTPUT_NAME "NativeVI_Core" PREFIX "" SUFFIX ".dll")
target_include_directories(nativevi_core PUBLIC include src)
target_link_libraries(nativevi_core PUBLIC
    nativevi_common
    nativevi_seh
    nvi_imgui
    d3d12
    dxgi
    d3dcompiler
)
nvi_apply_common_flags(nativevi_core)

# 7. Desktop DirectX 12 Simulator (NativeVI_Preview.exe)
add_executable(nativevi_preview WIN32
    src/preview/preview_main.cpp
)
set_target_properties(nativevi_preview PROPERTIES OUTPUT_NAME "NativeVI_Preview")
target_include_directories(nativevi_preview PRIVATE include src)
target_link_libraries(nativevi_preview PRIVATE
    nativevi_common
    d3d12
    dxgi
)
nvi_apply_common_flags(nativevi_preview)

# Copy runtime assets next to binaries on build
add_custom_command(TARGET nativevi_preview POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
        "${CMAKE_SOURCE_DIR}/assets"
        "$<TARGET_FILE_DIR:nativevi_preview>/assets"
    COMMENT "Copying NativeVI runtime assets..."
)

# 7b. Sample C-ABI Plugin DLL (100% standalone plugin_sdk.h + /MT)
add_library(nativevi_chaos SHARED
    plugins/nativevi_chaos/chaos_main.cpp
)
set_target_properties(nativevi_chaos PROPERTIES
    OUTPUT_NAME "nativevi_chaos"
    PREFIX ""
    SUFFIX ".dll"
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/$<CONFIG>/plugins"
)
target_include_directories(nativevi_chaos PRIVATE include)
nvi_apply_common_flags(nativevi_chaos)

# 8. Unit & Integration Tests (CTest)
if(BUILD_TESTING)
    add_executable(nativevi_tests
        tests/nativevi_tests.cpp
        src/core/pe_scanner.cpp
        src/core/pattern_scanner.cpp
        src/core/native_invoker.cpp
        src/core/fiber_scheduler.cpp
        src/core/macro_engine.cpp
        src/core/online_guard.cpp
        src/core/plugin_manager.cpp
        src/data/catalog_loader.cpp
        src/input/input_manager.cpp
        src/render/theme.cpp
        src/render/linear_ui.cpp
        src/modules/vehicle_options_module.cpp
        src/modules/vehicle_spawn_module.cpp
        src/modules/player_module.cpp
        src/modules/inspector_module.cpp
        src/modules/visuals_module.cpp
        src/modules/mission_module.cpp
        src/modules/creator_module.cpp
    )
    target_include_directories(nativevi_tests PRIVATE include src)
    target_compile_definitions(nativevi_tests PRIVATE NVI_HEADLESS_TESTS)
    target_link_libraries(nativevi_tests PRIVATE nativevi_common nativevi_seh nvi_imgui)
    nvi_apply_common_flags(nativevi_tests)

    add_test(NAME nativevi_unit_tests COMMAND nativevi_tests)
    set_tests_properties(nativevi_unit_tests PROPERTIES
        ENVIRONMENT "NATIVEVI_TEST_ROOT=${CMAKE_SOURCE_DIR};NATIVEVI_BIN_DIR=$<TARGET_FILE_DIR:nativevi_tests>"
    )

    add_test(NAME nativevi_preview_headless_smoke
        COMMAND $<TARGET_FILE:nativevi_preview> --headless-smoke-test --frames 30
    )
endif()
