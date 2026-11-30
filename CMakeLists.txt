# =============================================================================
# GBA Game Engine — PC-side tools (core libraries, gbe command-line tool, tests).
#
# The GBA runtime (runtime/) is NOT built here: it is compiled by devkitARM
# through each game project's Makefile.
#
#   cmake -S . -B build/host
#   cmake --build build/host --config Release
#   ctest --test-dir build/host -C Release --output-on-failure
# =============================================================================
cmake_minimum_required(VERSION 3.25)
project(gba_game_engine LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Our own code gets strict warnings; third-party code is compiled without them.
function(gbe_strict_warnings target)
    if(MSVC)
        target_compile_options(${target} PRIVATE /W4 /utf-8 /permissive-)
    else()
        target_compile_options(${target} PRIVATE -Wall -Wextra)
    endif()
endfunction()

# One output folder for executables, so gbe.exe and the tests sit side by side.
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/bin")

add_subdirectory(third_party)
add_subdirectory(core)
add_subdirectory(cli)

# The editor needs Qt 6 (D-003). Tell CMake where Qt is with
#   -DCMAKE_PREFIX_PATH=C:/Qt/6.8.3/msvc2022_64
# Without Qt, everything else still builds.
option(GBE_BUILD_EDITOR "Build the Qt editor (gbe_editor)" ON)
if(GBE_BUILD_EDITOR)
    find_package(Qt6 6.5 QUIET COMPONENTS Widgets)
    if(Qt6_FOUND)
        add_subdirectory(editor)
    else()
        message(STATUS "Qt 6 not found: the editor is skipped (set CMAKE_PREFIX_PATH to your Qt folder)")
    endif()
endif()

enable_testing()
add_subdirectory(tests)
