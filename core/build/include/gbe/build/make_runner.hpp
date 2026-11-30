#pragma once
// =============================================================================
// Build driver: runs `make` in a game project with devkitARM.
//
// devkitPro's make and compilers expect to run inside its MSYS2 shell (that is
// where DEVKITPRO and DEVKITARM are set). So we start
//   <devkitPro>\msys2\usr\bin\bash.exe -lc "cd '/c/path/to/project' && make"
// and capture everything it prints.
//
// The devkitPro folder is found explicitly (environment variable
// GBE_DEVKITPRO_ROOT, else C:\devkitPro) and never through PATH, because other
// tools on PATH can shadow devkitPro's programs (see PROJECT.md, Environment).
// =============================================================================

#include <filesystem>
#include <functional>
#include <optional>
#include <string>

namespace gbe::build {

struct Toolchain {
    std::filesystem::path devkitPro;  // e.g. C:\devkitPro
    std::filesystem::path bash;       // ...\msys2\usr\bin\bash.exe
};

std::optional<Toolchain> findToolchain(std::string& error);

// "C:\Users\me\Game" -> "/c/Users/me/Game".
std::string toMsysPath(const std::filesystem::path& path);

struct MakeResult {
    int exitCode = -1;
    std::string output;  // everything make and the compiler printed
    double seconds = 0;
};

// Runs `make <target>` in `projectDir`. `onLine` (optional) receives each output
// line as it arrives, so long builds show progress. It is called on the thread
// that called runMake. Works from console programs and from windowed programs
// (the editor): no console window appears.
MakeResult runMake(const Toolchain& toolchain, const std::filesystem::path& projectDir, const std::string& target,
                   const std::function<void(const std::string&)>& onLine = {});

}  // namespace gbe::build
