#pragma once
// =============================================================================
// Code generation: project folder -> generated/gen_*.{hpp,cpp,mk}.
//
//   loadProject -> lowerProject (Build IR) -> emitProject (text) -> write files
//
// Determinism: the output depends only on the project's files and the engine
// version. No dates, user names, absolute paths or random numbers, so the same
// project generates byte-identical files on every computer and in every folder.
//
// Ownership (D-012): only files whose name starts with "gen_" in generated/ are
// ever written or deleted. Nothing outside generated/ is touched, so scripts/,
// main.cpp and the Makefile always stay as the user left them.
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "gbe/codegen/build_ir.hpp"

namespace gbe::codegen {

struct GeneratedFile {
    std::string name;  // file name inside generated/, e.g. "gen_scene_main.cpp"
    std::string content;
};

// Prints the Build IR. The files are returned sorted by name.
std::vector<GeneratedFile> emitProject(const BuildIR& ir);

struct GenerateResult {
    int written = 0;    // new or changed files
    int unchanged = 0;  // already up to date (left untouched)
    int removed = 0;    // stale gen_* files deleted
};

std::optional<GenerateResult> generateProject(const std::filesystem::path& projectRoot, Diagnostics& diags);

}  // namespace gbe::codegen
