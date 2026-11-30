# Host unit tests (doctest). Run:  ctest --test-dir build/host -C Release --output-on-failure
add_executable(gbe_tests
    unit/test_main.cpp
    unit/test_helpers.cpp
    unit/test_common.cpp
    unit/test_model.cpp
    unit/test_assets.cpp
    unit/test_codegen.cpp
    unit/test_project_ops.cpp
    unit/test_editor.cpp
    unit/test_build.cpp)
target_link_libraries(gbe_tests PRIVATE gbe_editor_core gbe_build gbe_third_party_doctest)
# Tests read the samples and templates from the source tree.
target_compile_definitions(gbe_tests PRIVATE GBE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gbe_strict_warnings(gbe_tests)

add_test(NAME gbe_unit_tests COMMAND gbe_tests)

# End-to-end test: gbe new/import/add-sprite/build, plain make of the sample, and
# an mGBA check of OAM plus the reconstructed frame. Needs devkitPro and mGBA;
# exit code 2 (tool missing) is reported as "skipped". Opens mGBA windows briefly.
# Run only this one:  ctest --test-dir build/host -C Release -L emulator
find_package(Python3 COMPONENTS Interpreter)
if(Python3_Interpreter_FOUND)
    add_test(NAME gbe_pipeline_emulator
             COMMAND Python3::Interpreter "${CMAKE_CURRENT_SOURCE_DIR}/integration/test_pipeline.py")
    set_tests_properties(gbe_pipeline_emulator PROPERTIES
        LABELS emulator
        SKIP_RETURN_CODE 2
        TIMEOUT 600
        ENVIRONMENT "GBE_EXE=$<TARGET_FILE:gbe>")
endif()
