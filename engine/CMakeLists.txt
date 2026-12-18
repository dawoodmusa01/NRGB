cmake_minimum_required(VERSION 3.20)

# ---------------------------------------------------------------------------
# Single source of truth for the version: the VERSION file in the project
# root. Bump the version there only; CMake, the NSIS installer and the
# release staging script read it from that file. (The Inno Setup script
# and the app's .rc / About text still carry a literal copy - keep those
# in sync by hand, see installer/README.md.)
# ---------------------------------------------------------------------------
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/VERSION" NRGB_VERSION_LINES
     LIMIT_COUNT 1)
list(GET NRGB_VERSION_LINES 0 NRGB_VERSION)
string(STRIP "${NRGB_VERSION}" NRGB_VERSION)
if(NOT NRGB_VERSION MATCHES "^[0-9]+\\.[0-9]+\\.[0-9]+$")
    message(FATAL_ERROR
        "VERSION file must contain one MAJOR.MINOR.PATCH line, "
        "got: '${NRGB_VERSION}'")
endif()
set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS
             "${CMAKE_CURRENT_SOURCE_DIR}/VERSION")

project(NRGB VERSION ${NRGB_VERSION} LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Default to Release for single-config generators when the user did not
# pick a build type. Debug stays one flag away:
#   cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug
# Multi-config generators (Visual Studio, Xcode) ignore this and offer
# both configurations from one build tree.
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Release CACHE STRING
        "Build type (Debug, Release, RelWithDebInfo, MinSizeRel)" FORCE)
endif()

option(NRGB_BUILD_TESTS "Build the unit/simulation test executables" ON)
option(NRGB_ENABLE_QT_UI
       "Build the optional Qt 6 Widgets UI if Qt6 is found" ON)
option(NRGB_WARNINGS_AS_ERRORS "Treat compiler warnings as errors" OFF)
option(NRGB_ENABLE_EXPERIMENTAL
       "Link experimental driver modules (smart lights, peripheral/RAM module packs). OFF ships only verified/active paths; EXPERIMENTAL motherboard/own drivers stay because the SDK bridge and backend report them honestly."
       ON)
option(NRGB_ENABLE_LTO
       "Link-time optimization in Release where the toolchain supports it"
       ON)
option(NRGB_BUILD_FUZZERS
       "Build libFuzzer targets (Clang only, with ASan/UBSan)" OFF)

# One warning policy for every target we own (core, apps and tests).
function(nrgb_apply_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /permissive-)
        if(NRGB_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE /WX)
        endif()
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
        if(NRGB_WARNINGS_AS_ERRORS)
            target_compile_options(${target} PRIVATE -Werror)
        endif()
    endif()
endfunction()

# ---------------------------------------------------------------------------
# Core library: pure C++20, no Qt, builds and tests on Linux and Windows.
# ---------------------------------------------------------------------------
add_library(urgb_core
    cpp/src/json.cpp
    cpp/src/logger.cpp
    cpp/src/config.cpp
    cpp/src/device_database.cpp
    cpp/src/ownership.cpp
    cpp/src/driver.cpp
    cpp/src/effects.cpp
    cpp/src/hid_transport_win.cpp
    cpp/src/board_lighting_driver.cpp
    cpp/src/streaming.cpp
    cpp/src/universal_engine.cpp
    cpp/src/gpu_backend.cpp
    cpp/src/peripheral_drivers.cpp
    cpp/src/sdk_drivers.cpp
    cpp/src/lamparray_driver.cpp
    cpp/src/neuro_sdk.cpp
    cpp/src/detection.cpp
    cpp/src/selection.cpp
    cpp/src/ui_model.cpp
    cpp/src/ui_ux.cpp
    cpp/src/effects_engine.cpp
    cpp/src/conflict.cpp
    cpp/src/conflict_guard.cpp
    cpp/src/safety.cpp
    cpp/src/profiles.cpp
    cpp/src/app_settings.cpp
    cpp/src/app_session.cpp
    cpp/src/errors.cpp
    cpp/src/reliability.cpp
    cpp/src/pages.cpp
    cpp/src/tray.cpp
    cpp/src/backend_registry.cpp
    cpp/src/security.cpp
    cpp/src/asus_backend.cpp
    cpp/src/ram_backend.cpp
    cpp/src/ecosystem.cpp
    cpp/src/backend_info.cpp
    cpp/src/backend_profiles.cpp
    cpp/src/motherboard_drivers.cpp
    cpp/src/own_drivers.cpp
    cpp/src/sdk_bridge.cpp
)
if(NRGB_ENABLE_EXPERIMENTAL)
    target_sources(urgb_core PRIVATE
        cpp/src/modules/ram_drivers.cpp
        cpp/src/modules/types.cpp
        cpp/src/modules/colour_encoder.cpp
        cpp/src/modules/module.cpp
        cpp/src/modules/modules.cpp
        cpp/src/modules/smart-common.cpp
        cpp/src/modules/smart-hue.cpp
        cpp/src/modules/smart-lifx.cpp
        cpp/src/modules/smart-nanoleaf.cpp
        cpp/src/modules/smart-yeelight.cpp
        cpp/src/modules/smart-govee.cpp
        cpp/src/modules/smart-wiz.cpp
        cpp/src/modules/smart-kasa.cpp
        cpp/src/modules/smart-hyperx.cpp
    )
endif()
target_include_directories(urgb_core PUBLIC cpp/include)
target_compile_definitions(urgb_core PUBLIC
    NRGB_ENABLE_EXPERIMENTAL=$<BOOL:${NRGB_ENABLE_EXPERIMENTAL}>)

# LTO in Release only, and only where the toolchain proves support
# (MinGW -flto, MSVC /GL + /LTCG via CMake IPO). Debug stays fast.
if(NRGB_ENABLE_LTO)
    include(CheckIPOSupported)
    check_ipo_supported(RESULT NRGB_IPO_SUPPORTED OUTPUT NRGB_IPO_ERROR)
    if(NRGB_IPO_SUPPORTED)
        set_property(TARGET urgb_core PROPERTY
                     INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
        message(STATUS "LTO enabled for Release (urgb_core + apps)")
    else()
        message(STATUS "LTO not supported by this toolchain: ${NRGB_IPO_ERROR}")
    endif()
endif()
function(nrgb_apply_lto target)
    if(NRGB_ENABLE_LTO AND NRGB_IPO_SUPPORTED)
        set_property(TARGET ${target} PROPERTY
                     INTERPROCEDURAL_OPTIMIZATION_RELEASE TRUE)
    endif()
endfunction()
nrgb_apply_warnings(urgb_core)
if(MINGW)
    target_compile_options(urgb_core PRIVATE
        -ffunction-sections -fdata-sections)
endif()

# Console foundation check. On Windows it ships next to the GUI app as
# NRGB-core.exe (the name the installers and the portable package use);
# on other platforms it keeps the urgb_foundation name in the build root.
add_executable(urgb_foundation cpp/app/main.cpp)
target_link_libraries(urgb_foundation PRIVATE urgb_core)
nrgb_apply_lto(urgb_foundation)
nrgb_apply_warnings(urgb_foundation)

# Console backend behind the Electron UI: line-delimited JSON on
# stdin/stdout, stateful process (selection/ownership/safety state
# persists across requests). Builds on Linux too, where detection
# honestly reports not-present (no HID transport there).
add_executable(nrgb_backend cpp/app/backend_main.cpp)
target_link_libraries(nrgb_backend PRIVATE urgb_core)
nrgb_apply_lto(nrgb_backend)
target_compile_definitions(nrgb_backend PRIVATE
    NRGB_VERSION="${NRGB_VERSION}")
set_target_properties(nrgb_backend PROPERTIES OUTPUT_NAME "nrgb-backend")
nrgb_apply_warnings(nrgb_backend)

if(WIN32)
    # winmm: timeBeginPeriod(1) while streaming, so frame waits are
    # not quantized to the default ~15.6 ms scheduler tick.
    target_link_libraries(urgb_core PUBLIC setupapi hid advapi32 ws2_32 winmm)

    # Shipped Windows app: Win32 custom-drawn UI wired to urgb_core.
    # It is standalone - no Qt and no third-party DLLs. Output goes to
    # win32/<Config>/ so it can never overwrite the Qt target's
    # NRGB.exe, and Debug/Release builds never overwrite each other.
    add_executable(nrgb_win32 WIN32 cpp/app/win32_main.cpp cpp/app/nrgb.rc)
    target_link_libraries(nrgb_win32 PRIVATE urgb_core shell32 gdi32 user32 comdlg32 msimg32)
    nrgb_apply_lto(nrgb_win32)
    set_target_properties(nrgb_win32 PROPERTIES
        OUTPUT_NAME "NRGB"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/win32/$<CONFIG>")
    nrgb_apply_warnings(nrgb_win32)
    if(MINGW)
        # Static runtime: the shipped EXE needs no MinGW DLLs. This is
        # also what makes the Linux -> Windows MinGW cross-build produce
        # a genuinely standalone .exe (see BUILD-WINDOWS.txt).
        # Phase 2 size: unused sections garbage-collected and symbols
        # stripped in Release, so the static runtime does not carry
        # dead code into the shipped EXE.
        target_compile_options(nrgb_win32 PRIVATE
            -ffunction-sections -fdata-sections)
        target_link_options(nrgb_win32 PRIVATE
            -static -static-libgcc -static-libstdc++
            -Wl,--gc-sections
            $<$<CONFIG:Release>:-s>)
    endif()

    # WebView2 shell (owner decision 2026-12-14): the exact existing
    # frontend pages hosted in the Windows WebView2 runtime, so no
    # Chromium is bundled. SDK headers/loader are Microsoft's,
    # vendored under cpp/third_party/webview2 (BSD-3-Clause, see its
    # LICENSE.txt/NOTICE.txt); the loader DLL is loaded at runtime
    # from beside the EXE, so no import library is linked. Output
    # goes to webview2/<Config>/, separate from the Win32 app.
    add_executable(nrgb_webview2 WIN32 cpp/app/webview2_main.cpp cpp/app/nrgb.rc)
    target_include_directories(nrgb_webview2 PRIVATE
        cpp/third_party/webview2/include)
    target_link_libraries(nrgb_webview2 PRIVATE urgb_core
        shell32 user32 gdi32 ole32 oleaut32 advapi32 winhttp)
    nrgb_apply_lto(nrgb_webview2)
    set_target_properties(nrgb_webview2 PROPERTIES
        OUTPUT_NAME "NRGB"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/webview2/$<CONFIG>")
    nrgb_apply_warnings(nrgb_webview2)
    if(MINGW)
        target_compile_options(nrgb_webview2 PRIVATE
            -ffunction-sections -fdata-sections)
        target_link_options(nrgb_webview2 PRIVATE
            -municode
            -static -static-libgcc -static-libstdc++
            -Wl,--gc-sections
            $<$<CONFIG:Release>:-s>)
    endif()

    # Version resource for the console core too, so Windows
    # Properties shows the VERSION-file version / Musa01 like the app.
    target_sources(urgb_foundation PRIVATE cpp/app/nrgb-core.rc)
    set_target_properties(urgb_foundation PROPERTIES
        OUTPUT_NAME "NRGB-core"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/win32/$<CONFIG>")
    if(MINGW)
        target_compile_options(urgb_foundation PRIVATE
            -ffunction-sections -fdata-sections)
        target_link_options(urgb_foundation PRIVATE
            -static -static-libgcc -static-libstdc++
            -Wl,--gc-sections
            $<$<CONFIG:Release>:-s>)
    endif()

    # Electron backend: nrgb-backend.exe beside the Win32 app, same
    # standalone static-runtime treatment.
    target_sources(nrgb_backend PRIVATE cpp/app/nrgb-backend.rc)
    set_target_properties(nrgb_backend PROPERTIES
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/win32/$<CONFIG>")
    if(MINGW)
        target_compile_options(nrgb_backend PRIVATE
            -ffunction-sections -fdata-sections)
        target_link_options(nrgb_backend PRIVATE
            -static -static-libgcc -static-libstdc++
            -Wl,--gc-sections
            $<$<CONFIG:Release>:-s>)
    endif()
endif()

# ---------------------------------------------------------------------------
# Optional Qt 6 Widgets UI. Built only where Qt6 is available and only
# when NRGB_ENABLE_QT_UI is ON; the core, the Win32 app and the tests
# never depend on Qt. Output goes to qt/<Config>/, separate from the
# Win32 app, so the two NRGB.exe files can never overwrite each other.
# ---------------------------------------------------------------------------
if(NRGB_ENABLE_QT_UI)
    find_package(Qt6 QUIET COMPONENTS Widgets)
else()
    set(Qt6_FOUND FALSE)
endif()
if(Qt6_FOUND)
    message(STATUS "Qt6 found: optional Qt UI target enabled (qt/<Config>/)")
    add_executable(nrgb_ui WIN32 cpp/app/ui_main.cpp)
    target_link_libraries(nrgb_ui PRIVATE urgb_core Qt6::Widgets)
    set_target_properties(nrgb_ui PROPERTIES
        OUTPUT_NAME "NRGB"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/qt/$<CONFIG>")
    nrgb_apply_warnings(nrgb_ui)
elseif(NRGB_ENABLE_QT_UI)
    message(STATUS
        "Qt6 not found: optional Qt UI skipped "
        "(the standalone Win32 app does not need Qt)")
else()
    message(STATUS "Qt UI disabled (NRGB_ENABLE_QT_UI=OFF)")
endif()

# ---------------------------------------------------------------------------
# Tests. Mock/fake-controller tests prove software behaviour only; they
# are not evidence of hardware compatibility.
# ---------------------------------------------------------------------------
if(NRGB_BUILD_TESTS)
    enable_testing()

    function(nrgb_add_test target source)
        add_executable(${target} ${source})
        target_link_libraries(${target} PRIVATE urgb_core)
        nrgb_apply_warnings(${target})
        # WORKING_DIRECTORY is the source tree, not the build tree:
        # urgb_stage456_tests loads data/device-database.json and
        # data/research-catalog.json by relative path, so running it
        # from the build directory (CTest's default) made 17 checks
        # fail on a clean build while the same binary passed 155/155
        # from the source directory. Tests that write files use the
        # system temp directory, so this pollutes nothing.
        add_test(NAME ${target} COMMAND ${target} ${ARGN}
                 WORKING_DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR})
    endfunction()

    nrgb_add_test(urgb_tests cpp/tests/test_main.cpp)
    nrgb_add_test(urgb_stage3_tests cpp/tests/test_stage3.cpp
                  ${CMAKE_CURRENT_SOURCE_DIR}/data/device-database.json)
    nrgb_add_test(urgb_stage2_tests cpp/tests/test_stage2.cpp
                  ${CMAKE_CURRENT_SOURCE_DIR}/data/device-database.json)
    nrgb_add_test(nrgb_tests cpp/tests/test_nrgb.cpp)
    nrgb_add_test(urgb_stage456_tests cpp/tests/test_stage456.cpp)
    nrgb_add_test(urgb_stage678_tests cpp/tests/test_stage678.cpp)
    nrgb_add_test(nrgb_safety_tests cpp/tests/test_safety.cpp)
    nrgb_add_test(nrgb_tray_tests cpp/tests/test_tray.cpp)
    nrgb_add_test(nrgb_hardening_tests cpp/tests/test_hardening.cpp)
    nrgb_add_test(nrgb_simulation_tests cpp/tests/test_simulation.cpp)
    nrgb_add_test(nrgb_optimization_tests cpp/tests/test_optimization.cpp)
    nrgb_add_test(nrgb_phase3_tests cpp/tests/test_phase3.cpp)
    nrgb_add_test(nrgb_asus_tests cpp/tests/test_asus.cpp)
    nrgb_add_test(nrgb_ui_ux_tests cpp/tests/test_ui_ux.cpp)
    nrgb_add_test(nrgb_ram_tests cpp/tests/test_ram.cpp)
    nrgb_add_test(nrgb_ecosystem_tests cpp/tests/test_ecosystem.cpp)
    nrgb_add_test(nrgb_backend_tests cpp/tests/test_backend.cpp)
    nrgb_add_test(nrgb_streaming_tests cpp/tests/test_streaming.cpp)
    nrgb_add_test(nrgb_universal_tests cpp/tests/test_universal.cpp)
    nrgb_add_test(nrgb_sdk_tests cpp/tests/test_sdk_drivers.cpp)
    nrgb_add_test(nrgb_lamparray_tests cpp/tests/test_lamparray.cpp)
    if(NRGB_ENABLE_EXPERIMENTAL)
        nrgb_add_test(nrgb_neuro_sdk_tests cpp/tests/test_neuro_sdk.cpp)
    endif()
    nrgb_add_test(nrgb_own_drivers_tests cpp/tests/test_own_drivers.cpp)
    nrgb_add_test(nrgb_driver_activation_tests
                  cpp/tests/test_driver_activation.cpp
                  $<TARGET_FILE:nrgb_backend>)
    add_dependencies(nrgb_driver_activation_tests nrgb_backend)
    nrgb_add_test(nrgb_sdk_bridge_tests cpp/tests/test_sdk_bridge.cpp)
    nrgb_add_test(nrgb_app_session_tests cpp/tests/test_app_session.cpp)
    nrgb_add_test(nrgb_reliability_tests cpp/tests/test_reliability.cpp)
    nrgb_add_test(nrgb_conflict_guard_tests cpp/tests/test_conflict_guard.cpp)
    nrgb_add_test(nrgb_host_bridge_tests cpp/tests/test_host_bridge.cpp)
endif()

# ---------------------------------------------------------------------------
# Fuzz targets (opt-in, Clang libFuzzer + ASan/UBSan). They exercise
# the JSON parser and the backend line-protocol packet handling with
# malformed input; a crash or sanitizer report is a bug to fix, not
# a test to skip. Run: tools/run-fuzz.sh
# ---------------------------------------------------------------------------
if(NRGB_BUILD_FUZZERS)
    if(NOT CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        message(FATAL_ERROR
            "NRGB_BUILD_FUZZERS needs Clang (libFuzzer); "
            "got ${CMAKE_CXX_COMPILER_ID}")
    endif()
    foreach(fuzz_target fuzz_json fuzz_sdk_bridge)
        add_executable(${fuzz_target} cpp/fuzz/${fuzz_target}.cpp)
        target_link_libraries(${fuzz_target} PRIVATE urgb_core)
        target_compile_options(${fuzz_target} PRIVATE
            -fsanitize=fuzzer,address,undefined
            -fno-sanitize-recover=all)
        target_link_options(${fuzz_target} PRIVATE
            -fsanitize=fuzzer,address,undefined)
    endforeach()
endif()

# ---------------------------------------------------------------------------
# Install layout (cmake --install <build> --prefix <dir>):
#   <dir>/NRGB.exe, <dir>/NRGB-core.exe   (Windows Win32 app + core check)
#   <dir>/qt/NRGB.exe                     (optional Qt UI, kept separate)
#   <dir>/data/, <dir>/docs/, LICENSE, VERSION, CHANGELOG.md
# The release script stages dist/windows and dist/portable the same way.
# ---------------------------------------------------------------------------
if(WIN32)
    install(TARGETS nrgb_win32 urgb_foundation nrgb_backend
            RUNTIME DESTINATION .)
    if(Qt6_FOUND)
        install(TARGETS nrgb_ui RUNTIME DESTINATION qt)
    endif()
endif()
install(FILES data/device-database.json data/research-catalog.json
        DESTINATION data)
install(FILES docs/USER-MANUAL.md docs/KNOWN-LIMITATIONS.md
              docs/BACKENDS-AND-SDK.md docs/HARDWARE-MATRIX.md
              docs/RELEASE-NOTES-v${NRGB_VERSION}.md
              docs/RAM-COMPATIBILITY-MATRIX.md docs/ECOSYSTEM-SYNC-REPORT.md
              docs/VENDOR-SDK-RESEARCH.md docs/ADAPTER-STATUS.md
              docs/SDK-ALTERNATIVE.md
        DESTINATION docs)
install(FILES LICENSE VERSION CHANGELOG.md DESTINATION .)

message(STATUS "N/RGB ${NRGB_VERSION} (${CMAKE_BUILD_TYPE}) - "
               "tests=${NRGB_BUILD_TESTS} qt-ui=${NRGB_ENABLE_QT_UI} "
               "experimental=${NRGB_ENABLE_EXPERIMENTAL} lto=${NRGB_ENABLE_LTO}")
