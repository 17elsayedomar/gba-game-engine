add_executable(gbe main.cpp)
target_link_libraries(gbe PRIVATE gbe_codegen gbe_build)
# Fallback for finding the engine's runtime/ folder when gbe.exe runs from the build tree.
target_compile_definitions(gbe PRIVATE GBE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gbe_strict_warnings(gbe)
