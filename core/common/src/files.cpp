#include "gbe/common/files.hpp"

#include <fstream>
#include <sstream>

namespace fs = std::filesystem;

namespace gbe {

std::optional<std::string> readFile(const fs::path& path, std::string& error) {
    std::ifstream file(path, std::ios::binary);
    if (!file) {
        error = "cannot open '" + path.generic_string() + "'";
        return std::nullopt;
    }
    std::ostringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

WriteOutcome writeFileIfChanged(const fs::path& path, const std::string& content, std::string& error) {
    std::error_code ec;
    if (fs::exists(path, ec)) {
        std::string ignored;
        if (auto old = readFile(path, ignored); old && *old == content) return WriteOutcome::Unchanged;
    }
    if (path.has_parent_path()) fs::create_directories(path.parent_path(), ec);
    std::ofstream file(path, std::ios::binary | std::ios::trunc);
    if (!file) {
        error = "cannot write '" + path.generic_string() + "'";
        return WriteOutcome::Failed;
    }
    file << content;
    file.close();
    if (!file) {
        error = "writing '" + path.generic_string() + "' failed";
        return WriteOutcome::Failed;
    }
    return WriteOutcome::Written;
}

std::string relativeGenericPath(const fs::path& path, const fs::path& base) {
    std::error_code ec;
    fs::path relative = fs::relative(path, base, ec);
    if (ec || relative.empty()) return path.generic_string();
    return relative.generic_string();
}

}  // namespace gbe
