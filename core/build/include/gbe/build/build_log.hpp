#pragma once
// =============================================================================
// Reading compiler output: finds GCC's error and warning lines such as
//   scripts/player.cpp:12:5: error: expected ';' before '}' token
// so the editor's Console can show them with file and line.
// Paths stay as GCC printed them (relative to the project folder, or MSYS
// style "/c/..." for files elsewhere).
// =============================================================================

#include <string>
#include <vector>

namespace gbe::build {

struct CompilerMessage {
    enum class Kind { Error, Warning, Note };
    Kind kind = Kind::Error;
    std::string file;
    int line = 0;
    int column = 0;  // 0 when GCC did not print one
    std::string message;
};

// Returns the messages in the order they appear. Linker errors without a line
// number ("undefined reference to ...") are returned with line 0.
std::vector<CompilerMessage> parseCompilerOutput(const std::string& output);

}  // namespace gbe::build
