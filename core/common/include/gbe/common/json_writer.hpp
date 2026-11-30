#pragma once
// =============================================================================
// Canonical JSON text for project files (D-005).
//
// "Canonical" means: one fixed way to write any given data, so saving the same
// data always produces the same bytes, and Git diffs show only real changes.
//   - keys sorted alphabetically (nlohmann::json keeps objects sorted)
//   - 2-space indentation, "\n" line endings, a final newline
//   - arrays of plain values on one line: "position": [100, 60]
//   - arrays containing objects or arrays: one element per line
// =============================================================================

#include <string>

#include "nlohmann/json.hpp"

namespace gbe {

std::string writeCanonicalJson(const nlohmann::json& value);

}  // namespace gbe
