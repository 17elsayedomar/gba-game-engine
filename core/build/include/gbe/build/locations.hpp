#pragma once
// =============================================================================
// Where the engine's own files and external programs are.
//
// Every location can be overridden with an environment variable, so tests and
// unusual installations work without changing code.
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>

namespace gbe::build {

// The value of an environment variable, or "" when it is not set.
std::string environmentVariable(const char* name);

// The engine's runtime/ folder (which new projects' Makefiles point to):
//   1. $GBE_HOME/runtime
//   2. the first parent folder of `executable` that contains runtime/
//   3. the source tree the tools were built from
std::filesystem::path findEngineRuntime(const std::filesystem::path& executable);

// mGBA: $MGBA, else C:\Program Files\mGBA\mGBA.exe.
std::optional<std::filesystem::path> findEmulator(std::string& error);

}  // namespace gbe::build
