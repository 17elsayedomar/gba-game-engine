# Header-only libraries, exposed as CMake targets. "SYSTEM" hides their warnings.
add_library(gbe_third_party_json INTERFACE)
target_include_directories(gbe_third_party_json SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}")

add_library(gbe_third_party_stb INTERFACE)
target_include_directories(gbe_third_party_stb SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/stb")

add_library(gbe_third_party_doctest INTERFACE)
target_include_directories(gbe_third_party_doctest SYSTEM INTERFACE "${CMAKE_CURRENT_SOURCE_DIR}/doctest")
