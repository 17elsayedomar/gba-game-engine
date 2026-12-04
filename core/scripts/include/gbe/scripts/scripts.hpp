#pragma once
// =============================================================================
// Reading the user's scripts (D-017).
//
// A script is a header scripts/<name>.hpp containing a struct whose name
// matches the file name (PlayerController <-> player_controller.hpp). Its
// editor-visible values are the GBE_PROPERTY(...) lines:
//
//     GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame")
//
// The scanner is deliberately small and strict: it is not a C++ parser. It
// removes comments, finds the struct by name, and reads every GBE_PROPERTY
// line with a fixed grammar. Anything it does not understand is an error with
// file and line, never a guess.
//
// Property values in scene files use the same text rules as the runtime
// (gbe/property_text.hpp): fixed values as exact decimal text ("2.25"), int as a
// JSON whole number, bool as true/false.
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gbe/common/diagnostics.hpp"
#include "nlohmann/json.hpp"

namespace gbe::scripts {

enum class PropertyType { Fixed, Int, Bool };

// "gbe::fixed", "int", "bool": as written in the script.
std::string_view typeName(PropertyType type);

struct Property {
    PropertyType type = PropertyType::Fixed;
    std::string name;
    std::string defaultText;  // as written: "1.5", "3", "true"
    std::string help;
    int line = 0;  // 1-based line in the header
};

struct ScriptInfo {
    std::string name;    // "PlayerController"
    std::string header;  // project-relative: "scripts/player_controller.hpp"
    std::vector<Property> properties;  // in the order written

    const Property* findProperty(std::string_view name) const;
};

// "PlayerController" -> "player_controller", "HUDText" -> "hud_text".
std::string fileStemFor(std::string_view scriptName);

// A new script's name: starts with A-Z, then letters and digits, at most 48.
bool isValidScriptName(std::string_view name);

// Scans one header. Returns nothing if it is not a script (no struct matching
// the file name and no GBE_PROPERTY line) or if it has errors (added to diags).
// `file` is the project-relative path, used for the header and in messages.
std::optional<ScriptInfo> scanHeader(std::string_view text, const std::string& file, Diagnostics& diags);

// Scans every scripts/*.hpp of a project (not subfolders). Sorted by name.
std::vector<ScriptInfo> scanProject(const std::filesystem::path& projectRoot, Diagnostics& diags);

// --- Property values ------------------------------------------------------------

// The default as a scene value (JSON): "1.5" -> "1.5", "3" -> 3, "true" -> true.
nlohmann::json defaultValue(const Property& property);

// Checks a scene value for `property`. On success returns the C++ expression
// for the generated code (gbe::fixed::from_raw(576), 3, true) and sets `text`
// to its readable form ("2.25"). On failure adds an error naming `where`.
std::optional<std::string> valueExpression(const Property& property, const nlohmann::json& value,
                                           const std::string& file, const std::string& where, std::string& text,
                                           Diagnostics& diags);

// Exact decimal text of a fixed-point value in 1/256ths: 384 -> "1.5", -1 -> "-0.00390625".
std::string fixedText(long long raw);

// Checks fixed-point text typed by a user. Returns the stored value in 1/256ths,
// or nothing with `problem` set ("0.1 is not a multiple of 1/256; the closest
// values are 0.09765625 and 0.1015625").
std::optional<long long> parseFixedText(const std::string& text, std::string& problem);

}  // namespace gbe::scripts
