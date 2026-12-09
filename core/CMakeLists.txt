# =============================================================================
# UI-independent core libraries. The CLI and (from M1.3) the editor use the same
# code, so anything the command line can do, the editor can do too.
#
#   common   diagnostics, canonical JSON writing, text helpers, file helpers
#   model    project, scene and asset files (load, validate, save)
#   assets   PNG -> GBA tiles and palettes
#   scripts  reads the user's scripts/*.hpp: GBE_PROPERTY values (D-017)
#   codegen  model -> Build IR -> generated/ C++ files (deterministic)
#   build    runs make through devkitPro's MSYS2 shell, reads compiler errors
#   editor   the editor's open document: edits, undo/redo, save (no Qt!)
#
# None of these may use Qt or any other UI library (D-003).
# =============================================================================

add_library(gbe_common STATIC
    common/src/diagnostics.cpp
    common/src/files.cpp
    common/src/ids.cpp
    common/src/json_writer.cpp
    common/src/text.cpp)
target_include_directories(gbe_common PUBLIC common/include)
target_link_libraries(gbe_common PUBLIC gbe_third_party_json)
gbe_strict_warnings(gbe_common)

add_library(gbe_model STATIC
    model/src/project.cpp)
target_include_directories(gbe_model PUBLIC model/include)
target_link_libraries(gbe_model PUBLIC gbe_common)
gbe_strict_warnings(gbe_model)

add_library(gbe_assets STATIC
    assets/src/sprite_converter.cpp
    assets/src/tilemap_converter.cpp
    assets/src/png_write.cpp
    assets/src/sheet_unpack.cpp
    assets/src/stb_image_impl.cpp)
target_include_directories(gbe_assets PUBLIC assets/include)
target_link_libraries(gbe_assets PUBLIC gbe_common PRIVATE gbe_third_party_stb)
gbe_strict_warnings(gbe_assets)

# Code-generation templates (templates/**/*.tmpl) are compiled into the program,
# so gbe.exe never depends on finding template files at run time.
set(GBE_TEMPLATE_DIR "${PROJECT_SOURCE_DIR}/templates")
file(GLOB_RECURSE GBE_TEMPLATE_FILES CONFIGURE_DEPENDS "${GBE_TEMPLATE_DIR}/*.tmpl")
set(GBE_EMBEDDED_TEMPLATES "${CMAKE_CURRENT_BINARY_DIR}/gbe_embedded_templates.cpp")
add_custom_command(
    OUTPUT "${GBE_EMBEDDED_TEMPLATES}"
    COMMAND "${CMAKE_COMMAND}" "-DTEMPLATE_DIR=${GBE_TEMPLATE_DIR}"
            "-DOUTPUT=${GBE_EMBEDDED_TEMPLATES}"
            -P "${PROJECT_SOURCE_DIR}/cmake/embed_templates.cmake"
    DEPENDS ${GBE_TEMPLATE_FILES} "${PROJECT_SOURCE_DIR}/cmake/embed_templates.cmake"
    COMMENT "Embedding code-generation templates")

# Uses the runtime's property text parser (header only), so the editor and the
# GBA read "1.5" with exactly the same code.
add_library(gbe_scripts STATIC
    scripts/src/scripts.cpp)
target_include_directories(gbe_scripts PUBLIC scripts/include "${PROJECT_SOURCE_DIR}/runtime/include")
target_link_libraries(gbe_scripts PUBLIC gbe_common)
gbe_strict_warnings(gbe_scripts)

add_library(gbe_codegen STATIC
    codegen/src/emit.cpp
    codegen/src/generate.cpp
    codegen/src/lowering.cpp
    codegen/src/project_ops.cpp
    codegen/src/template.cpp
    "${GBE_EMBEDDED_TEMPLATES}")
target_include_directories(gbe_codegen PUBLIC codegen/include)
target_link_libraries(gbe_codegen PUBLIC gbe_model gbe_assets gbe_scripts)
gbe_strict_warnings(gbe_codegen)

add_library(gbe_build STATIC
    build/src/build_log.cpp
    build/src/locations.cpp
    build/src/make_runner.cpp)
target_include_directories(gbe_build PUBLIC build/include)
target_link_libraries(gbe_build PUBLIC gbe_common)
# Last fallback for finding the engine's runtime/ folder (tools run from the build tree).
target_compile_definitions(gbe_build PRIVATE GBE_SOURCE_DIR="${PROJECT_SOURCE_DIR}")
gbe_strict_warnings(gbe_build)

add_library(gbe_editor_core STATIC
    editor/src/document.cpp)
target_include_directories(gbe_editor_core PUBLIC editor/include)
target_link_libraries(gbe_editor_core PUBLIC gbe_codegen)
gbe_strict_warnings(gbe_editor_core)
