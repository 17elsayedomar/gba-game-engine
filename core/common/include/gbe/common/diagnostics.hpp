#pragma once
// =============================================================================
// Diagnostics: the errors and warnings a tool step reports to the user.
//
// Core functions never print and never throw at the caller. They add messages
// here and return "no result" on failure; the CLI prints them, and the editor
// (M1.3) will show them in its Console panel. Every message names the file it is
// about, so the user knows where to look.
// =============================================================================

#include <string>
#include <vector>

namespace gbe {

enum class Severity { Error, Warning };

struct Diagnostic {
    Severity severity = Severity::Error;
    std::string file;  // project-relative path, or empty when not about one file
    std::string message;
    int line = 0;  // 1-based line in `file`, or 0 when not about one line
};

class Diagnostics {
public:
    void error(std::string file, std::string message);
    void warning(std::string file, std::string message);
    void error(std::string file, int line, std::string message);
    void warning(std::string file, int line, std::string message);

    bool hasErrors() const;
    const std::vector<Diagnostic>& items() const { return items_; }

    // One line per message: "error: scenes/Main.scene: ...".
    std::string format() const;

private:
    std::vector<Diagnostic> items_;
};

}  // namespace gbe
