#include "gbe/build/make_runner.hpp"

#include <chrono>
#include <cstdio>
#include <cstdlib>

#include "gbe/build/locations.hpp"

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace fs = std::filesystem;

namespace gbe::build {

std::optional<Toolchain> findToolchain(std::string& error) {
    fs::path root = "C:/devkitPro";
    if (std::string value = environmentVariable("GBE_DEVKITPRO_ROOT"); !value.empty()) root = value;
    Toolchain toolchain{root, root / "msys2" / "usr" / "bin" / "bash.exe"};
    std::error_code ec;
    if (!fs::is_regular_file(toolchain.bash, ec)) {
        error = "devkitPro's MSYS2 shell not found at " + toolchain.bash.generic_string() +
                " (install devkitPro, or set GBE_DEVKITPRO_ROOT to its folder)";
        return std::nullopt;
    }
    if (!fs::is_regular_file(root / "devkitARM" / "bin" / "arm-none-eabi-g++.exe", ec)) {
        error = "devkitARM not found in " + root.generic_string() + " (install the GBA Development packages)";
        return std::nullopt;
    }
    return toolchain;
}

std::string toMsysPath(const fs::path& pathIn) {
    fs::path path = fs::absolute(pathIn).lexically_normal();
    std::string drive = path.root_name().generic_string();
    std::string rest = path.relative_path().generic_string();
    if (drive.size() == 2 && drive[1] == ':') {
        char letter = drive[0];
        if (letter >= 'A' && letter <= 'Z') letter = static_cast<char>(letter - 'A' + 'a');
        return "/" + std::string(1, letter) + "/" + rest;
    }
    return path.generic_string();
}

namespace {

// Wraps text in single quotes for bash; a ' inside becomes '\''.
std::string bashQuote(const std::string& text) {
    std::string out = "'";
    for (char c : text) out += c == '\'' ? std::string("'\\''") : std::string(1, c);
    return out + "'";
}

// Collects output and hands it on line by line.
struct LineSplitter {
    MakeResult& result;
    const std::function<void(const std::string&)>& onLine;
    std::string line;

    void add(const char* data, size_t size) {
        for (size_t i = 0; i < size; ++i) {
            line += data[i];
            if (data[i] == '\n') flush();
        }
    }
    void flush() {
        if (line.empty()) return;
        result.output += line;
        if (onLine) onLine(line);
        line.clear();
    }
};

#ifdef _WIN32
// Starts bash.exe with CreateProcess and reads its output through a pipe.
// (_popen would be shorter, but in a windowed program such as the editor it
// returns an unusable pipe and hangs, as Microsoft's documentation warns.)
// CREATE_NO_WINDOW keeps a console window from flashing up during builds.
int runProcess(const fs::path& exe, const std::string& script, LineSplitter& out, std::string& error) {
    SECURITY_ATTRIBUTES inherit{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE readEnd = nullptr, writeEnd = nullptr;
    if (!CreatePipe(&readEnd, &writeEnd, &inherit, 0)) {
        error = "could not create a pipe for the build output";
        return -1;
    }
    SetHandleInformation(readEnd, HANDLE_FLAG_INHERIT, 0);  // only the child's end is inherited

    STARTUPINFOW startup{};
    startup.cb = sizeof startup;
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdOutput = writeEnd;
    startup.hStdError = writeEnd;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);

    // The script contains only the project path (ASCII-safe for make anyway) and
    // fixed text, so a simple widening conversion through the filesystem library is enough.
    std::wstring commandLine = L"\"" + exe.wstring() + L"\" -lc \"" + fs::path(script).wstring() + L"\"";
    PROCESS_INFORMATION process{};
    BOOL started = CreateProcessW(nullptr, commandLine.data(), nullptr, nullptr, TRUE, CREATE_NO_WINDOW, nullptr,
                                  nullptr, &startup, &process);
    CloseHandle(writeEnd);  // our copy; the pipe ends when the child closes its copy
    if (!started) {
        CloseHandle(readEnd);
        error = "could not start " + exe.string();
        return -1;
    }
    char buffer[4096];
    DWORD got = 0;
    while (ReadFile(readEnd, buffer, sizeof buffer, &got, nullptr) && got > 0) out.add(buffer, got);
    CloseHandle(readEnd);

    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD exitCode = 1;
    GetExitCodeProcess(process.hProcess, &exitCode);
    CloseHandle(process.hProcess);
    CloseHandle(process.hThread);
    return static_cast<int>(exitCode);
}
#else
int runProcess(const fs::path& exe, const std::string& script, LineSplitter& out, std::string& error) {
    std::string command = "'" + exe.string() + "' -lc \"" + script + "\"";
    FILE* pipe = popen(command.c_str(), "r");
    if (!pipe) {
        error = "could not start " + exe.string();
        return -1;
    }
    char buffer[512];
    while (fgets(buffer, sizeof buffer, pipe)) out.add(buffer, std::char_traits<char>::length(buffer));
    return pclose(pipe);
}
#endif

}  // namespace

MakeResult runMake(const Toolchain& toolchain, const fs::path& projectDir, const std::string& target,
                   const std::function<void(const std::string&)>& onLine) {
    MakeResult result;
    std::string script = "cd " + bashQuote(toMsysPath(projectDir)) + " && make";
    if (!target.empty()) script += " " + bashQuote(target);
    script += " 2>&1";

    auto start = std::chrono::steady_clock::now();
    LineSplitter splitter{result, onLine, {}};
    std::string error;
    result.exitCode = runProcess(toolchain.bash, script, splitter, error);
    splitter.flush();
    if (!error.empty()) result.output += error + "\n";
    result.seconds = std::chrono::duration<double>(std::chrono::steady_clock::now() - start).count();
    return result;
}

}  // namespace gbe::build
