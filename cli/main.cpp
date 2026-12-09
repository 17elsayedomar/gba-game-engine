// =============================================================================
// gbe — the engine's command-line tool. It uses exactly the same core libraries
// as the editor will, so everything here also works without any window, for
// example in automated tests.
// =============================================================================

#include <cstdlib>
#include <filesystem>
#include <iostream>
#include <map>
#include <optional>
#include <string>
#include <vector>

#include "gbe/build/locations.hpp"
#include "gbe/build/make_runner.hpp"
#include "gbe/codegen/generate.hpp"
#include "gbe/codegen/project_ops.hpp"

namespace fs = std::filesystem;

namespace {

constexpr int kOk = 0;
constexpr int kFailed = 1;
constexpr int kUsage = 2;

const char* kHelp = R"(gbe - GBA Game Engine command-line tool

Usage:
  gbe new <folder> [--name <name>]
      Create a new project (scene "Main", Makefile, main.cpp, folders).
  gbe import <project> <image.png>
      Import a PNG as a sprite (copied into assets/, plus a .meta file).
  gbe unpack <project> <sprite> --width <w> --height <h>
      Split a sheet into one PNG+.meta per non-empty cell (original kept).
  gbe add-sprite <project> --name <name> --sprite <sprite> --x <x> --y <y>
                 [--priority <0-3>] [--scene <scene name>]
      Add an object showing an imported sprite to a scene (default: start scene).
  gbe new-script <project> <ScriptName>
      Create scripts/<script_name>.hpp and .cpp (a D-pad movement starter).
      Never overwrites existing files.
  gbe add-script <project> --object <name> --script <ScriptName> [--scene <scene name>]
      Attach a script to an object (default: start scene).
  gbe generate <project>
      Check the project and write generated/gen_* files.
  gbe build <project>
      generate, then run make with devkitARM to produce the .gba ROM.
  gbe export <project> <folder>
      Self-contained source export: generated C++, scripts, a local runtime/
      copy, Makefile, README. Build the folder with only devkitARM (no editor).

<project> is the project folder (the one containing the .gbeproj file).
)";

void printDiagnostics(const gbe::Diagnostics& diags) { std::cerr << diags.format(); }

// Splits "--key value" options from positional arguments.
struct Args {
    std::vector<std::string> positional;
    std::map<std::string, std::string> options;
    bool ok = true;
};

Args parseArgs(int argc, char** argv, int first) {
    Args args;
    for (int i = first; i < argc; ++i) {
        std::string a = argv[i];
        if (a.rfind("--", 0) == 0) {
            if (i + 1 >= argc) {
                std::cerr << "error: " << a << " needs a value\n";
                args.ok = false;
                break;
            }
            args.options[a.substr(2)] = argv[++i];
        } else {
            args.positional.push_back(a);
        }
    }
    return args;
}

std::optional<int> parseInt(const std::string& text, const std::string& what) {
    try {
        size_t used = 0;
        int value = std::stoi(text, &used);
        if (used == text.size()) return value;
    } catch (...) {
    }
    std::cerr << "error: " << what << " must be a whole number, got \"" << text << "\"\n";
    return std::nullopt;
}

bool generate(const fs::path& project) {
    gbe::Diagnostics diags;
    auto result = gbe::codegen::generateProject(project, diags);
    printDiagnostics(diags);
    if (!result) return false;
    std::cout << "generated/: " << result->written << " written, " << result->unchanged << " unchanged, "
              << result->removed << " removed\n";
    return true;
}

int commandNew(const Args& args, const char* argv0) {
    if (args.positional.size() != 1) return kUsage;
    gbe::Diagnostics diags;
    std::string name = args.options.count("name") ? args.options.at("name") : "";
    bool ok = gbe::codegen::createProject(args.positional[0], name, gbe::build::findEngineRuntime(argv0), diags);
    printDiagnostics(diags);
    if (!ok) return kFailed;
    std::cout << "Created project in " << args.positional[0] << "\n";
    return kOk;
}

int commandImport(const Args& args) {
    if (args.positional.size() != 2) return kUsage;
    gbe::Diagnostics diags;
    auto meta = gbe::codegen::importSprite(args.positional[0], args.positional[1], diags);
    printDiagnostics(diags);
    if (!meta) return kFailed;
    std::cout << "Imported " << meta->path << " as sprite " << meta->id << "\n";
    return kOk;
}

int commandUnpack(const Args& args) {
    if (args.positional.size() != 2) return kUsage;
    if (!args.options.count("width") || !args.options.count("height")) {
        std::cerr << "error: --width and --height are required\n";
        return kUsage;
    }
    auto w = parseInt(args.options.at("width"), "--width");
    auto h = parseInt(args.options.at("height"), "--height");
    if (!w || !h) return kUsage;
    gbe::Diagnostics diags;
    auto created =
        gbe::codegen::unpackSpriteSheet(args.positional[0], args.positional[1], *w, *h, diags);
    printDiagnostics(diags);
    if (!created) return kFailed;
    std::cout << "Unpacked " << created->size() << " sprite(s) from " << args.positional[1] << "\n";
    for (const auto& meta : *created) std::cout << "  " << meta.path << "\n";
    return kOk;
}

int commandAddSprite(const Args& args) {
    if (args.positional.size() != 1) return kUsage;
    for (const char* required : {"name", "sprite", "x", "y"}) {
        if (!args.options.count(required)) {
            std::cerr << "error: --" << required << " is required\n";
            return kUsage;
        }
    }
    gbe::codegen::NewSpriteObject request;
    request.name = args.options.at("name");
    request.sprite = args.options.at("sprite");
    auto x = parseInt(args.options.at("x"), "--x");
    auto y = parseInt(args.options.at("y"), "--y");
    auto priority = parseInt(args.options.count("priority") ? args.options.at("priority") : "1", "--priority");
    if (!x || !y || !priority) return kUsage;
    request.x = *x;
    request.y = *y;
    request.priority = *priority;
    if (args.options.count("scene")) request.scene = args.options.at("scene");

    gbe::Diagnostics diags;
    bool ok = gbe::codegen::addSpriteObject(args.positional[0], request, diags);
    printDiagnostics(diags);
    if (!ok) return kFailed;
    std::cout << "Added object \"" << request.name << "\" at (" << request.x << ", " << request.y << ")\n";
    return kOk;
}

int commandNewScript(const Args& args) {
    if (args.positional.size() != 2) return kUsage;
    gbe::Diagnostics diags;
    bool ok = gbe::codegen::createScript(args.positional[0], args.positional[1], diags);
    printDiagnostics(diags);
    if (!ok) return kFailed;
    std::cout << "Created script " << args.positional[1] << " in scripts/\n";
    return kOk;
}

int commandAddScript(const Args& args) {
    if (args.positional.size() != 1) return kUsage;
    for (const char* required : {"object", "script"}) {
        if (!args.options.count(required)) {
            std::cerr << "error: --" << required << " is required\n";
            return kUsage;
        }
    }
    gbe::Diagnostics diags;
    bool ok = gbe::codegen::addScriptComponent(args.positional[0], args.options.at("object"), args.options.at("script"),
                                               args.options.count("scene") ? args.options.at("scene") : "", diags);
    printDiagnostics(diags);
    if (!ok) return kFailed;
    std::cout << "Attached script " << args.options.at("script") << " to \"" << args.options.at("object") << "\"\n";
    return kOk;
}

int commandGenerate(const Args& args) {
    if (args.positional.size() != 1) return kUsage;
    return generate(args.positional[0]) ? kOk : kFailed;
}

int commandBuild(const Args& args) {
    if (args.positional.size() != 1) return kUsage;
    const fs::path project = args.positional[0];
    if (!generate(project)) return kFailed;

    std::string error;
    auto toolchain = gbe::build::findToolchain(error);
    if (!toolchain) {
        std::cerr << "error: " << error << "\n";
        return kFailed;
    }
    auto result = gbe::build::runMake(*toolchain, project, "", [](const std::string& line) { std::cout << line; });
    if (result.exitCode != 0) {
        std::cerr << "error: make failed (exit code " << result.exitCode << ")\n";
        return kFailed;
    }
    std::cout << "Build finished in " << result.seconds << " s\n";
    return kOk;
}

int commandExport(const Args& args, const char* argv0) {
    if (args.positional.size() != 2) return kUsage;
    gbe::Diagnostics diags;
    bool ok = gbe::codegen::exportSource(args.positional[0], args.positional[1],
                                         gbe::build::findEngineRuntime(argv0), diags);
    printDiagnostics(diags);
    if (!ok) return kFailed;
    std::cout << "Exported self-contained source to " << args.positional[1] << "\n";
    std::cout << "Build there with make (DEVKITARM set); see README.md\n";
    return kOk;
}

}  // namespace

int main(int argc, char** argv) {
    if (argc < 2) {
        std::cout << kHelp;
        return kUsage;
    }
    std::string command = argv[1];
    if (command == "help" || command == "--help" || command == "-h") {
        std::cout << kHelp;
        return kOk;
    }
    Args args = parseArgs(argc, argv, 2);
    if (!args.ok) return kUsage;

    int code = kUsage;
    if (command == "new") code = commandNew(args, argv[0]);
    else if (command == "import") code = commandImport(args);
    else if (command == "unpack") code = commandUnpack(args);
    else if (command == "add-sprite") code = commandAddSprite(args);
    else if (command == "new-script") code = commandNewScript(args);
    else if (command == "add-script") code = commandAddScript(args);
    else if (command == "generate") code = commandGenerate(args);
    else if (command == "build") code = commandBuild(args);
    else if (command == "export") code = commandExport(args, argv[0]);
    else std::cerr << "error: unknown command \"" << command << "\"\n";

    if (code == kUsage) std::cerr << "\n" << kHelp;
    return code;
}
