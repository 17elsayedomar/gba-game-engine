#include "gbe/common/diagnostics.hpp"

namespace gbe {

void Diagnostics::error(std::string file, std::string message) {
    items_.push_back({Severity::Error, std::move(file), std::move(message)});
}

void Diagnostics::warning(std::string file, std::string message) {
    items_.push_back({Severity::Warning, std::move(file), std::move(message)});
}

void Diagnostics::error(std::string file, int line, std::string message) {
    items_.push_back({Severity::Error, std::move(file), std::move(message), line});
}

void Diagnostics::warning(std::string file, int line, std::string message) {
    items_.push_back({Severity::Warning, std::move(file), std::move(message), line});
}

bool Diagnostics::hasErrors() const {
    for (const Diagnostic& d : items_) {
        if (d.severity == Severity::Error) return true;
    }
    return false;
}

std::string Diagnostics::format() const {
    std::string out;
    for (const Diagnostic& d : items_) {
        out += d.severity == Severity::Error ? "error: " : "warning: ";
        if (!d.file.empty()) out += d.file + (d.line > 0 ? ":" + std::to_string(d.line) : "") + ": ";
        out += d.message + "\n";
    }
    return out;
}

}  // namespace gbe
