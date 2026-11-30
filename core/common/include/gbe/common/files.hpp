#pragma once
// =============================================================================
// File helpers. All text is read and written in binary mode, so "\n" stays "\n"
// on Windows (no silent conversion to "\r\n"). That is required for
// byte-identical output (D-005, golden tests).
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>

namespace gbe {

std::optional<std::string> readFile(const std::filesystem::path& path, std::string& error);

// Writes `content`, creating parent folders. When the file already holds exactly
// this content it is left untouched (its timestamp too, so make doesn't rebuild).
enum class WriteOutcome { Written, Unchanged, Failed };
WriteOutcome writeFileIfChanged(const std::filesystem::path& path, const std::string& content,
                                std::string& error);

// Path relative to `base`, with forward slashes ("assets/robot.png").
std::string relativeGenericPath(const std::filesystem::path& path, const std::filesystem::path& base);

}  // namespace gbe
