cmake_minimum_required(VERSION 3.20)
project(NRGB VERSION 0.9.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

add_library(urgb_core
    cpp/src/json.cpp
    cpp/src/logger.cpp
    cpp/src/config.cpp
    cpp/src/device_database.cpp
    cpp/src/ownership.cpp
    cpp/src/driver.cpp
    cpp/src/effects.cpp
    cpp/src/hid_transport_win.cpp
    cpp/src/aura_driver.cpp
    cpp/src/peripheral_drivers.cpp
    cpp/src/detection.cpp
    cpp/src/selection.cpp
    cpp/src/ui_model.cpp
    cpp/src/effects_engine.cpp
    cpp/src/conflict.cpp
    cpp/src/safety.cpp
    cpp/src/profiles.cpp
    cpp/src/app_settings.cpp
    cpp/src/pages.cpp
    cpp/src/tray.cpp
)
target_include_directories(urgb_core PUBLIC cpp/include)
if(MSVC)
    target_compile_options(urgb_core PRIVATE /W4)
else()
    target_compile_options(urgb_core PRIVATE -Wall -Wextra)
endif()

add_executable(urgb_foundation cpp/app/main.cpp)
target_link_libraries(urgb_foundation PRIVATE urgb_core)

enable_testing()
add_executable(urgb_tests cpp/tests/test_main.cpp)
target_link_libraries(urgb_tests PRIVATE urgb_core)
add_test(NAME urgb_unit_tests COMMAND urgb_tests)

add_executable(urgb_stage3_tests cpp/tests/test_stage3.cpp)
target_link_libraries(urgb_stage3_tests PRIVATE urgb_core)
add_test(NAME urgb_stage3_tests
         COMMAND urgb_stage3_tests ${CMAKE_CURRENT_SOURCE_DIR}/data/device-database.json)

add_executable(urgb_stage2_tests cpp/tests/test_stage2.cpp)
target_link_libraries(urgb_stage2_tests PRIVATE urgb_core)
add_test(NAME urgb_stage2_tests
         COMMAND urgb_stage2_tests ${CMAKE_CURRENT_SOURCE_DIR}/data/device-database.json)

if(WIN32)
    target_link_libraries(urgb_core PUBLIC setupapi hid advapi32)

    # Shipped Windows app: Win32 custom-drawn UI wired to urgb_core
    # (no Qt needed). Output goes to a win32/ subfolder so it can
    # never overwrite the Qt target's NRGB.exe in the build root.
    add_executable(nrgb_win32 WIN32 cpp/app/win32_main.cpp cpp/app/nrgb.rc)
    target_link_libraries(nrgb_win32 PRIVATE urgb_core shell32 gdi32 user32)
    set_target_properties(nrgb_win32 PROPERTIES
        OUTPUT_NAME "NRGB"
        RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/win32")
    if(MSVC)
        target_compile_options(nrgb_win32 PRIVATE /W4)
    else()
        target_compile_options(nrgb_win32 PRIVATE -Wall -Wextra)
    endif()
    if(MINGW)
        # Static runtime: the shipped EXE needs no MinGW DLLs.
        target_link_options(nrgb_win32 PRIVATE
            -static -static-libgcc -static-libstdc++)
    endif()
endif()

# Qt 6 Widgets UI: built only where Qt6 is available (Dawood's PC).
# The core library and tests never depend on Qt.
find_package(Qt6 QUIET COMPONENTS Widgets)
if(Qt6_FOUND)
    message(STATUS "Qt6 found: UI target enabled")
    add_executable(nrgb_ui cpp/app/ui_main.cpp)
    target_link_libraries(nrgb_ui PRIVATE urgb_core Qt6::Widgets)
    set_target_properties(nrgb_ui PROPERTIES OUTPUT_NAME "NRGB")
else()
    message(STATUS "Qt6 not found: UI target skipped (build on Windows PC)")
endif()

add_executable(nrgb_tests cpp/tests/test_nrgb.cpp)
target_link_libraries(nrgb_tests PRIVATE urgb_core)
add_test(NAME nrgb_blueprint_tests COMMAND nrgb_tests)

add_executable(urgb_stage456_tests cpp/tests/test_stage456.cpp)
target_link_libraries(urgb_stage456_tests PRIVATE urgb_core)
add_test(NAME urgb_stage456_tests COMMAND urgb_stage456_tests)

add_executable(urgb_stage678_tests cpp/tests/test_stage678.cpp)
target_link_libraries(urgb_stage678_tests PRIVATE urgb_core)
add_test(NAME urgb_stage678_tests COMMAND urgb_stage678_tests)

add_executable(nrgb_safety_tests cpp/tests/test_safety.cpp)
target_link_libraries(nrgb_safety_tests PRIVATE urgb_core)
add_test(NAME nrgb_safety_tests COMMAND nrgb_safety_tests)

add_executable(nrgb_tray_tests cpp/tests/test_tray.cpp)
target_link_libraries(nrgb_tray_tests PRIVATE urgb_core)
add_test(NAME nrgb_tray_tests COMMAND nrgb_tray_tests)

add_executable(nrgb_hardening_tests cpp/tests/test_hardening.cpp)
target_link_libraries(nrgb_hardening_tests PRIVATE urgb_core)
add_test(NAME nrgb_hardening_tests COMMAND nrgb_hardening_tests)

add_executable(nrgb_simulation_tests cpp/tests/test_simulation.cpp)
target_link_libraries(nrgb_simulation_tests PRIVATE urgb_core)
add_test(NAME nrgb_simulation_tests COMMAND nrgb_simulation_tests)
