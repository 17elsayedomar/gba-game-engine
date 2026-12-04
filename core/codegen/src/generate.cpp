#include <algorithm>
#include <set>
#include <stdexcept>

#include "gbe/codegen/generate.hpp"
#include "gbe/common/files.hpp"

namespace fs = std::filesystem;

namespace gbe::codegen {
namespace {

// main.cpp belongs to the user (it is scaffolding), so it is never changed
// here. Projects made before M2.1 have a game loop without gen::update(); then
// scripts would silently never run. Say exactly which line to add instead.
bool checkMainLoop(const model::Project& project, const BuildIR& ir, Diagnostics& diags) {
    std::string error;
    auto text = readFile(project.root / "main.cpp", error);
    if (!text || text->find("gen::update()") != std::string::npos) return true;
    const std::string message =
        "the game loop does not call gen::update(), so scripts never run and nothing moves. Add this line "
        "inside \"while (true) {\", before gbe::wait_for_vblank():   gen::update();";
    if (ir.usesScripts()) {
        diags.error("main.cpp", message);
        return false;
    }
    diags.warning("main.cpp", message);
    return true;
}

}  // namespace

std::optional<GenerateResult> generateProject(const fs::path& projectRoot, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return std::nullopt;
    return generateProject(*project, diags);
}

std::optional<GenerateResult> generateProject(const model::Project& project, Diagnostics& diags) {
    auto ir = lowerProject(project, diags);
    if (!ir) return std::nullopt;
    if (!checkMainLoop(project, *ir, diags)) return std::nullopt;

    std::vector<GeneratedFile> files;
    try {
        files = emitProject(*ir);
    } catch (const std::logic_error& e) {
        diags.error("", std::string("internal error in the code generator (please report it): ") + e.what());
        return std::nullopt;
    }

    const fs::path folder = project.root / "generated";
    std::error_code ec;
    if (fs::exists(folder, ec) && !fs::is_directory(folder, ec)) {
        diags.error("generated", "exists but is not a folder");
        return std::nullopt;
    }
    fs::create_directories(folder, ec);

    GenerateResult result;
    std::set<std::string> names;
    for (const GeneratedFile& file : files) {
        names.insert(file.name);
        std::string error;
        switch (writeFileIfChanged(folder / file.name, file.content, error)) {
            case WriteOutcome::Written: ++result.written; break;
            case WriteOutcome::Unchanged: ++result.unchanged; break;
            case WriteOutcome::Failed: diags.error("generated/" + file.name, error); return std::nullopt;
        }
    }

    // Remove gen_ files this project no longer produces (e.g. a deleted scene).
    // Anything else in generated/ is not ours: warn, but never touch it.
    std::vector<fs::path> entries;
    for (const auto& entry : fs::directory_iterator(folder, ec)) entries.push_back(entry.path());
    std::sort(entries.begin(), entries.end());
    for (const fs::path& path : entries) {
        std::string name = path.filename().generic_string();
        if (names.count(name)) continue;
        if (name.rfind("gen_", 0) == 0 && fs::is_regular_file(path, ec)) {
            fs::remove(path, ec);
            if (ec) {
                diags.error("generated/" + name, "could not delete this outdated generated file");
                return std::nullopt;
            }
            ++result.removed;
        } else {
            diags.warning("generated/" + name,
                          "is not a generated (gen_) file, so it was left alone; put your own code in scripts/");
        }
    }
    return result;
}

}  // namespace gbe::codegen
