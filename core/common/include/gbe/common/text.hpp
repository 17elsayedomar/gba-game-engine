#pragma once
// =============================================================================
// Text helpers used to write generated code: comments, identifiers, hex numbers.
// All of them are pure functions: same input, same output (determinism).
// =============================================================================

#include <cstdint>
#include <string>
#include <string_view>

namespace gbe {

// Generated code is wrapped to this many columns.
inline constexpr size_t kLineWidth = 80;

// Word-wraps `text` into "// " comment lines starting with `indent`. Each line
// ends with "\n". A single word longer than the line is kept whole.
std::string wrapComment(std::string_view indent, std::string_view text, size_t width = kLineWidth);

// A section heading comment: indent + "// --- Title " + dashes up to `width`.
std::string ruleComment(std::string_view indent, std::string_view title, size_t width = kLineWidth);

// Makes user text safe inside a // comment: control characters (such as a
// newline, which would end the comment) become spaces.
std::string commentSafe(std::string_view text);

// Turns a user-visible name into a C++ identifier in lower_snake_case:
// "My Hero-2" -> "my_hero_2", "2player" -> "n2player", "class" -> "class_".
// The result can still collide with another name; callers add suffixes.
std::string toIdentifier(std::string_view name);

// lower_snake_case -> PascalCase: "my_hero_2" -> "MyHero2".
std::string toPascalCase(std::string_view identifier);

// Fixed-format hexadecimal: hex4(0x1cfb) == "0x1CFB", hex8(1) == "0x00000001".
std::string hex4(std::uint16_t value);
std::string hex8(std::uint32_t value);

// "1 tile" / "4 tiles".
std::string plural(long long count, std::string_view singular, std::string_view pluralForm);

}  // namespace gbe
