add_executable(gbe main.cpp)
target_link_libraries(gbe PRIVATE gbe_codegen gbe_build)
gbe_strict_warnings(gbe)
