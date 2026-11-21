cmake_minimum_required(VERSION 3.24)

project(sow_skip_dialogue
    VERSION 1.0.0
    DESCRIPTION "sow-modloader plugin: safely skip Nemesis captain speeches and dialogues on keypress"
    LANGUAGES CXX)

if(NOT CMAKE_SIZEOF_VOID_P EQUAL 8)
    message(FATAL_ERROR "The game is 64-bit only; configure with an x64 toolchain.")
endif()
if(NOT MSVC)
    message(FATAL_ERROR "Only the MSVC toolchain is supported.")
endif()

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
# Static CRT: the plugin does not depend on the installed redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

option(SKIP_DIALOGUE_BUILD_TESTS "Build unit tests" ON)

set(SOW_MODLOADER_DIR "${CMAKE_CURRENT_SOURCE_DIR}/../sow-modloader"
    CACHE PATH "Path to the sow-modloader repository")

if(NOT EXISTS "${SOW_MODLOADER_DIR}/include/sml/plugin_api.h")
    message(FATAL_ERROR
        "sow-modloader plugin API not found at '${SOW_MODLOADER_DIR}/include/sml/plugin_api.h'. "
        "Clone sow-modloader beside this repository or pass -DSOW_MODLOADER_DIR=<path>.")
endif()

if(NOT EXISTS "${SOW_MODLOADER_DIR}/thirdparty/imgui/imgui.cpp")
    message(FATAL_ERROR
        "sow-modloader Dear ImGui sources not found at '${SOW_MODLOADER_DIR}/thirdparty/imgui'.")
endif()

add_library(skip_dialogue_warnings INTERFACE)
target_compile_options(skip_dialogue_warnings INTERFACE /W4 /permissive- /utf-8)
target_compile_definitions(skip_dialogue_warnings INTERFACE
    WIN32_LEAN_AND_MEAN NOMINMAX UNICODE _UNICODE)

add_library(sml_api INTERFACE)
target_include_directories(sml_api INTERFACE "${SOW_MODLOADER_DIR}/include")

# Compile the exact Dear ImGui core version vendored by sow-modloader (SML_IMGUI_VERSION).
add_library(imgui_core STATIC
    "${SOW_MODLOADER_DIR}/thirdparty/imgui/imgui.cpp"
    "${SOW_MODLOADER_DIR}/thirdparty/imgui/imgui_draw.cpp"
    "${SOW_MODLOADER_DIR}/thirdparty/imgui/imgui_tables.cpp"
    "${SOW_MODLOADER_DIR}/thirdparty/imgui/imgui_widgets.cpp")
target_include_directories(imgui_core PUBLIC "${SOW_MODLOADER_DIR}/thirdparty/imgui")
target_compile_options(imgui_core PRIVATE /W0)

add_library(skip_dialogue_core STATIC
    src/config.cpp
    src/config.h
    src/filter.cpp
    src/filter.h
    src/key_names.cpp
    src/key_names.h
    src/skip_state.cpp
    src/skip_state.h
    src/stats.h)
target_include_directories(skip_dialogue_core PUBLIC src)
target_link_libraries(skip_dialogue_core PRIVATE sml_api skip_dialogue_warnings)

add_library(skip_dialogue SHARED
    src/guard.cpp
    src/guard.h
    src/hooks.cpp
    src/hooks.h
    src/input.cpp
    src/input.h
    src/panel.cpp
    src/panel.h
    src/patterns.h
    src/plugin.cpp)
target_link_libraries(skip_dialogue PRIVATE
    sml_api
    imgui_core
    skip_dialogue_core
    skip_dialogue_warnings)
set_target_properties(skip_dialogue PROPERTIES OUTPUT_NAME "skip-dialogue")

install(TARGETS skip_dialogue RUNTIME DESTINATION mods/skip-dialogue)

if(SKIP_DIALOGUE_BUILD_TESTS)
    enable_testing()
    add_executable(core_test tests/core_test.cpp)
    target_link_libraries(core_test PRIVATE skip_dialogue_core sml_api skip_dialogue_warnings)
    add_test(NAME core_test COMMAND core_test)
endif()
