# Turns every templates/**/*.tmpl file into a C++ string constant.
# Run by the build:  cmake -DTEMPLATE_DIR=<dir> -DOUTPUT=<file.cpp> -P embed_templates.cmake
#
# Carriage returns are removed, so a Windows checkout with CRLF line endings still
# produces byte-identical generated code.

file(GLOB_RECURSE files RELATIVE "${TEMPLATE_DIR}" "${TEMPLATE_DIR}/*.tmpl")
list(SORT files)

set(out "// Created by cmake/embed_templates.cmake from templates/. Do not edit.\n")
string(APPEND out "#include \"gbe/codegen/template.hpp\"\n\n")
string(APPEND out "namespace gbe::codegen {\nnamespace {\n\n")
string(APPEND out "struct EmbeddedTemplate {\n    std::string_view name;\n    std::string_view text;\n};\n\n")
string(APPEND out "constexpr EmbeddedTemplate kTemplates[] = {\n")
foreach(name IN LISTS files)
    file(READ "${TEMPLATE_DIR}/${name}" content)
    string(REPLACE "\r" "" content "${content}")
    string(APPEND out "    {\"${name}\", R\"gbe_template(${content})gbe_template\"},\n")
endforeach()
string(APPEND out "};\n\n}  // namespace\n\n")
string(APPEND out "std::optional<std::string_view> findTemplate(std::string_view name) {\n")
string(APPEND out "    for (const EmbeddedTemplate& t : kTemplates) {\n")
string(APPEND out "        if (t.name == name) return t.text;\n    }\n    return std::nullopt;\n}\n\n")
string(APPEND out "}  // namespace gbe::codegen\n")

# Only touch the output when it changed, so unrelated builds stay incremental.
if(EXISTS "${OUTPUT}")
    file(READ "${OUTPUT}" old)
    if(old STREQUAL out)
        return()
    endif()
endif()
file(WRITE "${OUTPUT}" "${out}")
