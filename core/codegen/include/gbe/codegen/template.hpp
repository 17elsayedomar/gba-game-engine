#pragma once
// =============================================================================
// Logic-less text templates (templates/README.md describes the rules).
//
// A missing template or an unknown {{name}} is a bug in the engine, not a user
// mistake, so it throws std::logic_error; generateProject() turns that into an
// "internal error" message.
// =============================================================================

#include <map>
#include <optional>
#include <string>
#include <string_view>

namespace gbe::codegen {

using TemplateVars = std::map<std::string, std::string>;

// Looks up an embedded template by its path below templates/, e.g. "codegen/banner_cpp.tmpl".
std::optional<std::string_view> findTemplate(std::string_view name);

std::string renderTemplateText(std::string_view text, const TemplateVars& vars, std::string_view nameForErrors);
std::string renderTemplate(std::string_view name, const TemplateVars& vars);

// renderTemplate without the final "\n": for blocks inserted into other templates.
std::string renderBlock(std::string_view name, const TemplateVars& vars);

}  // namespace gbe::codegen
