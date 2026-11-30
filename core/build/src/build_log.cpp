#include "gbe/build/build_log.hpp"

#include <regex>
#include <sstream>

namespace gbe::build {

std::vector<CompilerMessage> parseCompilerOutput(const std::string& output) {
    // file:line[:column]: (fatal error|error|warning|note): text
    // The file part may not contain ':' so that "make: ***" lines don't match;
    // GCC under MSYS prints "/c/..." paths, never "C:/...".
    static const std::regex located(R"(^([^:\s][^:]*):(\d+):(?:(\d+):)? (fatal error|error|warning|note): (.*)$)");
    // ld: "main.cpp:(.text.main+0x1c): undefined reference to `foo'"
    static const std::regex linker(R"(^([^:\s][^:]*):\(.*\): (undefined reference to .*)$)");

    std::vector<CompilerMessage> messages;
    std::istringstream lines(output);
    std::string line;
    while (std::getline(lines, line)) {
        if (!line.empty() && line.back() == '\r') line.pop_back();
        std::smatch m;
        if (std::regex_match(line, m, located)) {
            CompilerMessage message;
            const std::string kind = m[4].str();
            message.kind = kind == "warning" ? CompilerMessage::Kind::Warning
                           : kind == "note"  ? CompilerMessage::Kind::Note
                                             : CompilerMessage::Kind::Error;
            message.file = m[1].str();
            message.line = std::stoi(m[2].str());
            message.column = m[3].matched ? std::stoi(m[3].str()) : 0;
            message.message = m[5].str();
            messages.push_back(std::move(message));
        } else if (std::regex_match(line, m, linker)) {
            messages.push_back({CompilerMessage::Kind::Error, m[1].str(), 0, 0, m[2].str()});
        }
    }
    return messages;
}

}  // namespace gbe::build
