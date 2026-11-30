#pragma once
// =============================================================================
// Stable IDs: every object, component, asset and scene gets a random 64-bit ID
// written as prefix + 16 hex digits, e.g. "obj_7f3a91c2d4e5b610" (D-005).
// References between files use IDs, so renaming something never breaks them.
//
// IDs are random on purpose: two people creating objects at the same time will
// not pick the same ID, so their work can be merged. They are only created when
// the user creates something; generating code never invents IDs, which keeps the
// generated output deterministic.
// =============================================================================

#include <string>
#include <string_view>

namespace gbe {

// Prefixes in use: "scn" scene, "obj" game object, "cmp" component, "ast" asset.
std::string newId(std::string_view prefix);

// True for prefix + "_" + exactly 16 lowercase hex digits.
bool isValidId(std::string_view id, std::string_view prefix);

}  // namespace gbe
