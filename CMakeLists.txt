cmake_minimum_required(VERSION 3.28)
project(AlgorithmVisualizer VERSION 1.4.0
    DESCRIPTION "Sorting, pathfinding and graph algorithms, step by step"
    HOMEPAGE_URL "https://github.com/sandersirge/AlgorithmVisualizer"
    LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
# No C++ modules here: without the scan, compile_commands.json has no @...modmap arguments that only
# exist after a build (clang-tidy reads it right after configuring), and builds start sooner
set(CMAKE_CXX_SCAN_FOR_MODULES OFF)

# Programs (and Windows DLLs) go to <build>/bin, static libraries to <build>/lib
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    set(CMAKE_BUILD_TYPE Debug CACHE STRING "Build type" FORCE)
endif()

option(ALGOVIZ_BUILD_GUI "Build the app (needs SFML and Dear ImGui); OFF builds only the core and tests" ON)
option(ALGOVIZ_FETCH_SFML "Download and build SFML if SFML 3.1 is not installed" ON)
option(ALGOVIZ_MACOS_BUNDLE "macOS: build Algorithm Visualizer.app instead of a plain algoviz program" OFF)
option(ALGOVIZ_SANITIZE "Build this project's targets with AddressSanitizer and UndefinedBehaviorSanitizer" OFF)
if(ALGOVIZ_SANITIZE AND MSVC)
    # MSVC refuses /fsanitize=address together with the run-time checks of its default Debug flags
    string(REGEX REPLACE "/RTC[1csu]*" "" CMAKE_CXX_FLAGS_DEBUG "${CMAKE_CXX_FLAGS_DEBUG}")
endif()

include(FetchContent)

if(ALGOVIZ_BUILD_GUI)
    # SFML 3.1: the system package (MSYS2 mingw-w64-ucrt-x86_64-sfml, Homebrew sfml, apt libsfml-dev
    # when it is new enough) or else downloaded and built, so the project also builds on a bare machine.
    # Audio: the sorting tab's optional sound (miniaudio inside SFML opens the device at run time)
    find_package(SFML 3.1 QUIET COMPONENTS Graphics Window System Audio)
    if(SFML_FOUND)
        message(STATUS "Using installed SFML ${SFML_VERSION}")
    elseif(ALGOVIZ_FETCH_SFML)
        message(STATUS "SFML 3.1 not found; downloading and building it (first configure only)")
        FetchContent_Declare(SFML
            GIT_REPOSITORY https://github.com/SFML/SFML.git
            GIT_TAG 3.1.0
            GIT_SHALLOW ON
            EXCLUDE_FROM_ALL
            SYSTEM)
        set(SFML_BUILD_AUDIO ON CACHE BOOL "" FORCE)
        set(SFML_BUILD_NETWORK OFF CACHE BOOL "" FORCE)
        FetchContent_MakeAvailable(SFML)
    else()
        message(FATAL_ERROR "SFML 3.1 not found. Install it or configure with -DALGOVIZ_FETCH_SFML=ON.")
    endif()

    # Dear ImGui (no CMake project of its own) and its SFML backend, ImGui-SFML. Pinned to the
    # newest pair that is released and works together.
    FetchContent_Declare(imgui
        GIT_REPOSITORY https://github.com/ocornut/imgui.git
        GIT_TAG v1.91.9b
        GIT_SHALLOW ON)
    FetchContent_MakeAvailable(imgui)
    set(IMGUI_DIR ${imgui_SOURCE_DIR})
    set(IMGUI_SFML_IMGUI_DEMO OFF CACHE BOOL "" FORCE)
    # The SFML targets exist already (found or downloaded above), so ImGui-SFML must not search
    # again: its own find_package(SFML) fails with a CMake that does not search the MSYS2 prefix
    # (e.g. the CMake bundled with CLion), on SFML's FreeType dependency.
    set(IMGUI_SFML_FIND_SFML OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(ImGui-SFML
        GIT_REPOSITORY https://github.com/SFML/imgui-sfml.git
        GIT_TAG v3.0
        GIT_SHALLOW ON
        EXCLUDE_FROM_ALL
        SYSTEM)
    FetchContent_MakeAvailable(ImGui-SFML)
    # ImGui-SFML 3.0 still calls touch functions that SFML 3.1 marks deprecated
    if(NOT MSVC)
        target_compile_options(ImGui-SFML PRIVATE -Wno-deprecated-declarations)
    endif()
endif()

# Warnings (and sanitizers when enabled) for every target of this project, not for downloaded libraries
function(algoviz_target_options target)
    if(MSVC)
        # /utf-8: the sources contain UTF-8 text (arrows in captions)
        target_compile_options(${target} PRIVATE /W4 /permissive- /utf-8)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra -Wpedantic)
    endif()
    if(CMAKE_CXX_COMPILER_ID MATCHES "Clang")
        # A temporary passed by reference to a coroutine (see Generator in core/generator.hpp)
        target_compile_options(${target} PRIVATE -Werror=dangling)
    endif()
    if(ALGOVIZ_SANITIZE)
        if(MSVC)
            target_compile_options(${target} PRIVATE /fsanitize=address)
        else()
            # Every report stops the program, so a test with undefined behaviour fails;
            # _GLIBCXX_ASSERTIONS adds bounds checks to std::vector::operator[] and friends
            set(flags -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer)
            target_compile_options(${target} PRIVATE ${flags})
            target_compile_definitions(${target} PRIVATE _GLIBCXX_ASSERTIONS)
            target_link_options(${target} PUBLIC ${flags})
        endif()
    endif()
endfunction()

# On Windows copy the DLLs next to an executable so it starts from anywhere.
function(copy_runtime_dlls target)
    if(WIN32)
        add_custom_command(TARGET ${target} POST_BUILD
            COMMAND ${CMAKE_COMMAND} -E
                    $<IF:$<BOOL:$<TARGET_RUNTIME_DLLS:${target}>>,copy_if_different,true>
                    $<TARGET_RUNTIME_DLLS:${target}> $<TARGET_FILE_DIR:${target}>
            COMMAND_EXPAND_LISTS)
    endif()
endfunction()

# Algorithms, events and the player (no SFML or ImGui): used by the app and the tests.
file(GLOB_RECURSE CORE_SOURCES CONFIGURE_DEPENDS src/core/*.cpp)
add_library(algoviz_core STATIC ${CORE_SOURCES})
# version.hpp: the version, description and homepage from project() above
configure_file(cmake/version.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/core/version.hpp @ONLY)
target_include_directories(algoviz_core PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/inc ${CMAKE_CURRENT_BINARY_DIR}/generated)
algoviz_target_options(algoviz_core)
# The code view's Python snippets (code/*.py, see core/code.hpp), compiled in as text
file(GLOB CODE_SNIPPETS CONFIGURE_DEPENDS ${CMAKE_CURRENT_SOURCE_DIR}/code/*.py)
add_custom_command(OUTPUT ${CMAKE_CURRENT_BINARY_DIR}/generated/core/code_snippets.cpp
    COMMAND ${CMAKE_COMMAND} -DCODE_DIR=${CMAKE_CURRENT_SOURCE_DIR}/code
            -DOUTPUT=${CMAKE_CURRENT_BINARY_DIR}/generated/core/code_snippets.cpp
            -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake/code_snippets.cmake
    DEPENDS ${CODE_SNIPPETS} ${CMAKE_CURRENT_SOURCE_DIR}/cmake/code_snippets.cmake
    COMMENT "Embedding the code view's snippets")
target_sources(algoviz_core PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/core/code_snippets.cpp)

if(ALGOVIZ_BUILD_GUI)
    # The tabs and panels as a library, so gui_logic_test can use them without a window
    file(GLOB GUI_SOURCES CONFIGURE_DEPENDS src/gui/*.cpp)
    add_library(algoviz_gui STATIC ${GUI_SOURCES})
    target_link_libraries(algoviz_gui PUBLIC algoviz_core ImGui-SFML::ImGui-SFML SFML::Graphics SFML::Audio)
    algoviz_target_options(algoviz_gui)
    # The open-file dialog (gui/file_dialog.hpp) runs on a thread; on Windows it is the common dialog
    find_package(Threads REQUIRED)
    target_link_libraries(algoviz_gui PRIVATE Threads::Threads)
    if(WIN32)
        target_link_libraries(algoviz_gui PRIVATE comdlg32 ole32)
    endif()
    add_executable(algoviz src/main.cpp)
    target_link_libraries(algoviz PRIVATE algoviz_gui)
    algoviz_target_options(algoviz)

    # The icon (drawn by res/make_icons.py). Linux and macOS: the window icon is compiled in as PNG bytes.
    file(READ ${CMAKE_CURRENT_SOURCE_DIR}/res/algoviz-128.png ICON_HEX HEX)
    string(REGEX REPLACE "([0-9a-f][0-9a-f])" "0x\\1," ICON_BYTES "${ICON_HEX}")
    configure_file(cmake/icon_data.hpp.in ${CMAKE_CURRENT_BINARY_DIR}/generated/gui/icon_data.hpp @ONLY)
    set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS res/algoviz-128.png)
    if(WIN32)
        # Windows: icon and version information as resources of algoviz.exe
        enable_language(RC)
        set(ALGOVIZ_ICO ${CMAKE_CURRENT_SOURCE_DIR}/res/algoviz.ico)
        configure_file(cmake/algoviz.rc.in ${CMAKE_CURRENT_BINARY_DIR}/generated/algoviz.rc @ONLY)
        target_sources(algoviz PRIVATE ${CMAKE_CURRENT_BINARY_DIR}/generated/algoviz.rc)
        set_property(DIRECTORY APPEND PROPERTY CMAKE_CONFIGURE_DEPENDS res/algoviz.ico)
    endif()
    if(APPLE AND ALGOVIZ_MACOS_BUNDLE)
        # macOS: <build>/bin/Algorithm Visualizer.app with the icon and an Info.plist
        set(ICNS ${CMAKE_CURRENT_SOURCE_DIR}/res/algoviz.icns)
        set_source_files_properties(${ICNS} PROPERTIES MACOSX_PACKAGE_LOCATION Resources)
        target_sources(algoviz PRIVATE ${ICNS})
        set_target_properties(algoviz PROPERTIES
            MACOSX_BUNDLE TRUE
            OUTPUT_NAME "Algorithm Visualizer"
            MACOSX_BUNDLE_INFO_PLIST ${CMAKE_CURRENT_SOURCE_DIR}/cmake/Info.plist.in
            MACOSX_BUNDLE_EXECUTABLE_NAME "Algorithm Visualizer"
            MACOSX_BUNDLE_BUNDLE_NAME "Algorithm Visualizer"
            MACOSX_BUNDLE_GUI_IDENTIFIER io.github.sandersirge.algorithmvisualizer
            MACOSX_BUNDLE_ICON_FILE algoviz.icns
            MACOSX_BUNDLE_SHORT_VERSION_STRING ${PROJECT_VERSION}
            MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
            MACOSX_BUNDLE_COPYRIGHT "${PROJECT_HOMEPAGE_URL}")
    endif()
    if(MINGW)
        # A GUI application: no console window next to it
        target_link_options(algoviz PRIVATE -mwindows)
    endif()
    copy_runtime_dlls(algoviz)
endif()

# Tests (no window needed): ctest --test-dir <build folder>
include(CTest)
if(BUILD_TESTING)
    foreach(name sort_test player_test path_test graph_test editor_test benchmark_test race_test fuzz_test gif_test flow_test graph_more_test maze_test grid_graph_test structures_test code_test scenario_test)
        add_executable(${name} tests/${name}.cpp)
        target_link_libraries(${name} PRIVATE algoviz_core)
        algoviz_target_options(${name})
        add_test(NAME ${name} COMMAND ${name})
    endforeach()
    # The same events as the web version: compares with the fixture its tests use too
    add_executable(parity_test tests/parity_test.cpp)
    target_link_libraries(parity_test PRIVATE algoviz_core)
    algoviz_target_options(parity_test)
    add_test(NAME parity_test COMMAND parity_test ${CMAKE_CURRENT_SOURCE_DIR}/web/src/app/core/parity-fixture.ts)
    # The code view: code_test also checks that the web version's copy of the snippets is up to date;
    # the snippets themselves run on small inputs when there is a Python 3
    target_compile_definitions(code_test PRIVATE ALGOVIZ_SOURCE_DIR="${CMAKE_CURRENT_SOURCE_DIR}")
    find_package(Python3 COMPONENTS Interpreter)
    if(Python3_Interpreter_FOUND)
        add_test(NAME code_snippets_test
            COMMAND Python3::Interpreter ${CMAKE_CURRENT_SOURCE_DIR}/tests/code_snippets_test.py
                    ${CMAKE_CURRENT_SOURCE_DIR}/code)
    else()
        message(STATUS "No Python 3: code_snippets_test is skipped")
    endif()
    if(ALGOVIZ_BUILD_GUI)
        # The tabs' logic (captions, options) without opening a window
        add_executable(gui_logic_test tests/gui_logic_test.cpp)
        target_link_libraries(gui_logic_test PRIVATE algoviz_gui)
        algoviz_target_options(gui_logic_test)
        copy_runtime_dlls(gui_logic_test)
        add_test(NAME gui_logic_test COMMAND gui_logic_test)
    endif()
endif()
