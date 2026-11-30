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

enable_testing()
add_subdirectory(tests)
