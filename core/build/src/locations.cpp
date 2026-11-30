#include "gbe/build/locations.hpp"

#include <cstdlib>

namespace fs = std::filesystem;

namespace gbe::build {

std::string environmentVariable(const char* name) {
#ifdef _MSC_VER
    char* value = nullptr;
    size_t length = 0;
    std::string result;
    if (_dupenv_s(&value, &length, name) == 0 && value) {
        result = value;
        std::free(value);
    }
    return result;
#else
    const char* value = std::getenv(name);
    return value ? value : "";
#endif
}

fs::path findEngineRuntime(const fs::path& executable) {
    auto isRuntime = [](const fs::path& p) {
        std::error_code ec;
        return fs::is_regular_file(p / "include" / "gbe" / "core.hpp", ec);
    };
    if (std::string home = environmentVariable("GBE_HOME"); !home.empty() && isRuntime(fs::path(home) / "runtime")) {
        return fs::path(home) / "runtime";
    }
    std::error_code ec;
    for (fs::path dir = fs::absolute(executable, ec).parent_path(); !dir.empty(); dir = dir.parent_path()) {
        if (isRuntime(dir / "runtime")) return dir / "runtime";
        if (dir == dir.parent_path()) break;
    }
    return fs::path(GBE_SOURCE_DIR) / "runtime";
}

std::optional<fs::path> findEmulator(std::string& error) {
    fs::path path = "C:/Program Files/mGBA/mGBA.exe";
    if (std::string value = environmentVariable("MGBA"); !value.empty()) path = value;
    std::error_code ec;
    if (!fs::is_regular_file(path, ec)) {
        error = "mGBA not found at " + path.generic_string() + " (install mGBA, or set MGBA to mGBA.exe)";
        return std::nullopt;
    }
    return path;
}

}  // namespace gbe::build
