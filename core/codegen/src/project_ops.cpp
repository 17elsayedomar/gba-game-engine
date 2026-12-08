#include "gbe/codegen/project_ops.hpp"

#include <cctype>

#include "gbe/assets/png_write.hpp"
#include "gbe/assets/sheet_unpack.hpp"
#include "gbe/assets/sprite_converter.hpp"
#include "gbe/codegen/generate.hpp"
#include "gbe/codegen/template.hpp"
#include "gbe/common/files.hpp"
#include "gbe/common/ids.hpp"
#include "gbe/common/text.hpp"
#include "gbe/scripts/scripts.hpp"

namespace fs = std::filesystem;

namespace gbe::codegen {
namespace {

bool isValidProjectName(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (char c : name) {
        bool ok = std::isalnum(static_cast<unsigned char>(c)) || c == ' ' || c == '_' || c == '-';
        if (!ok) return false;
    }
    return true;
}

bool sameDrive(const fs::path& a, const fs::path& b) {
    std::string x = a.root_name().generic_string(), y = b.root_name().generic_string();
    if (x.size() != y.size()) return false;
    for (size_t i = 0; i < x.size(); ++i) {
        if (std::tolower(static_cast<unsigned char>(x[i])) != std::tolower(static_cast<unsigned char>(y[i]))) return false;
    }
    return true;
}

// Is `path` inside `folder` (both absolute and normalized)?
bool isInside(const fs::path& path, const fs::path& folder) {
    fs::path relative = path.lexically_relative(folder);
    return !relative.empty() && relative.native()[0] != '.';
}

bool write(const fs::path& path, const std::string& content, Diagnostics& diags, const fs::path& root) {
    std::string error;
    if (writeFileIfChanged(path, content, error) == WriteOutcome::Failed) {
        diags.error(relativeGenericPath(path, root), error);
        return false;
    }
    return true;
}

}  // namespace

std::string makeRuntimePath(const fs::path& projectFolder, const fs::path& engineRuntime, Diagnostics& diags) {
    fs::path project = fs::absolute(projectFolder).lexically_normal();
    fs::path runtime = fs::absolute(engineRuntime).lexically_normal();
    std::string result;
    if (sameDrive(project, runtime)) {
        result = runtime.lexically_relative(project).generic_string();
    }
    if (result.empty()) {
        // devkitPro's make runs in MSYS2, where drive C: is written /c.
        std::string drive = runtime.root_name().generic_string();
        result = drive.size() == 2 && drive[1] == ':'
                     ? "/" + std::string(1, static_cast<char>(std::tolower(static_cast<unsigned char>(drive[0])))) +
                           "/" + runtime.relative_path().generic_string()
                     : runtime.generic_string();
    }
    if (result.find(' ') != std::string::npos) {
        diags.warning("Makefile", "the engine path \"" + result +
                                      "\" contains a space, which make cannot handle; move the engine or the "
                                      "project to a folder without spaces");
    }
    return result;
}

bool createProject(const fs::path& folderIn, const std::string& nameIn, const fs::path& engineRuntime,
                   Diagnostics& diags) {
    std::error_code ec;
    const fs::path folder = fs::absolute(folderIn, ec).lexically_normal();
    const std::string display = folderIn.generic_string();
    if (fs::exists(folder, ec) && (!fs::is_directory(folder, ec) || !fs::is_empty(folder, ec))) {
        diags.error(display, "already exists and is not an empty folder");
        return false;
    }
    std::string name = nameIn.empty() ? folder.filename().generic_string() : nameIn;
    if (!isValidProjectName(name)) {
        diags.error(display, "project name \"" + name +
                                 "\" must be 1-64 characters: letters, digits, spaces, _ and - only");
        return false;
    }
    if (!fs::is_regular_file(engineRuntime / "include" / "gbe" / "core.hpp", ec)) {
        diags.error(engineRuntime.generic_string(), "is not the engine's runtime folder (include/gbe/core.hpp missing)");
        return false;
    }

    model::Scene scene;
    scene.id = newId("scn");
    scene.name = "Main";
    scene.backgroundColor = "#000000";

    model::ProjectSettings settings;
    settings.name = name;
    settings.romTitle = model::defaultRomTitle(name);
    settings.startScene = scene.id;

    TemplateVars vars = {{"project_name", name},
                         {"target", toIdentifier(name)},
                         {"runtime_path", makeRuntimePath(folder, engineRuntime, diags)}};

    for (const char* sub : {"assets", "scenes", "scripts"}) {
        fs::create_directories(folder / sub, ec);
        if (ec) {
            diags.error(display, std::string("could not create the folder ") + sub);
            return false;
        }
    }
    bool ok = write(folder / (name + ".gbeproj"), model::serializeProjectSettings(settings), diags, folder) &&
              write(folder / "scenes" / "Main.scene", model::serializeScene(scene), diags, folder) &&
              write(folder / "Makefile", renderTemplate("scaffold/Makefile.tmpl", vars), diags, folder) &&
              write(folder / "main.cpp", renderTemplate("scaffold/main_cpp.tmpl", vars), diags, folder) &&
              write(folder / ".gitignore", renderTemplate("scaffold/gitignore.tmpl", vars), diags, folder) &&
              write(folder / "scripts" / "README.md", renderTemplate("scaffold/scripts_readme.tmpl", vars), diags,
                    folder);
    if (!ok) return false;
    return generateProject(folder, diags).has_value();
}

std::optional<model::AssetMeta> importSprite(const fs::path& projectRoot, const fs::path& imageIn, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return std::nullopt;
    std::error_code ec;
    const fs::path image = fs::absolute(imageIn, ec).lexically_normal();
    const fs::path assetsFolder = (project->root / "assets").lexically_normal();
    const std::string display = imageIn.generic_string();

    if (!fs::is_regular_file(image, ec)) {
        diags.error(display, "file not found");
        return std::nullopt;
    }
    // Check the image converts before changing anything.
    if (!assets::convertSpriteFile(image, display, diags)) return std::nullopt;

    const fs::path destination = isInside(image, assetsFolder) ? image : assetsFolder / image.filename();
    const std::string rel = relativeGenericPath(destination, project->root);
    fs::path metaPath = destination;
    metaPath += ".meta";
    if (fs::exists(metaPath, ec)) {
        diags.error(rel, "is already imported (" + relativeGenericPath(metaPath, project->root) + " exists)");
        return std::nullopt;
    }
    if (destination != image) {
        if (fs::exists(destination, ec)) {
            std::string error;
            auto a = readFile(destination, error), b = readFile(image, error);
            if (!a || !b || *a != *b) {
                diags.error(rel, "a different file with this name is already in assets/; rename one of them");
                return std::nullopt;
            }
        } else {
            fs::create_directories(assetsFolder, ec);
            fs::copy_file(image, destination, ec);
            if (ec) {
                diags.error(rel, "could not copy the image into assets/: " + ec.message());
                return std::nullopt;
            }
        }
    }

    model::AssetMeta meta;
    meta.id = newId("ast");
    meta.path = rel;
    if (!write(metaPath, model::serializeAssetMeta(meta), diags, project->root)) return std::nullopt;
    return meta;
}

std::optional<std::vector<model::AssetMeta>> unpackSpriteSheet(const fs::path& projectRoot, const std::string& sprite,
                                                               int cellWidth, int cellHeight, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return std::nullopt;

    std::vector<const model::AssetMeta*> candidates;
    for (const model::AssetMeta& asset : project->assets) {
        bool match = asset.id == sprite || asset.path == sprite ||
                     fs::path(asset.path).stem().generic_string() == sprite;
        if (match) candidates.push_back(&asset);
    }
    if (candidates.size() != 1) {
        diags.error(project->projectFile,
                    candidates.empty() ? "no imported sprite \"" + sprite + "\""
                                       : "\"" + sprite + "\" matches several sprites; use its path or ID");
        return std::nullopt;
    }
    const model::AssetMeta& source = *candidates[0];
    const std::string display = source.path;
    auto image = assets::loadPng(project->root / source.path, display, diags);
    if (!image) return std::nullopt;
    auto cells = assets::unpackGrid(*image, cellWidth, cellHeight, display, diags);
    if (!cells) return std::nullopt;

    // Check conversion and destinations before writing anything.
    const std::string stem = fs::path(source.path).stem().generic_string();
    const fs::path assetsFolder = project->root / "assets";
    std::vector<fs::path> destinations;
    destinations.reserve(cells->size());
    for (const assets::UnpackedCell& cell : *cells) {
        const std::string cellWhere =
            display + " cell " + std::to_string(cell.index) + " (" + std::to_string(cell.column) + "," +
            std::to_string(cell.row) + ")";
        if (!assets::convertSprite4bpp(cell.image, cellWhere, diags)) return std::nullopt;

        const fs::path png = assetsFolder / (stem + "_" + std::to_string(cell.index) + ".png");
        fs::path metaPath = png;
        metaPath += ".meta";
        const std::string rel = relativeGenericPath(png, project->root);
        std::error_code ec;
        if (fs::exists(png, ec) || fs::exists(metaPath, ec)) {
            diags.error(rel, "already exists; rename or remove it before unpacking again");
            return std::nullopt;
        }
        destinations.push_back(png);
    }

    std::vector<model::AssetMeta> created;
    created.reserve(cells->size());
    for (size_t i = 0; i < cells->size(); ++i) {
        const assets::UnpackedCell& cell = (*cells)[i];
        const fs::path& png = destinations[i];
        const std::string rel = relativeGenericPath(png, project->root);
        std::string writeError = assets::writePng(png, cell.image.width, cell.image.height, cell.image.rgba);
        if (!writeError.empty()) {
            diags.error(rel, writeError);
            return std::nullopt;
        }

        model::AssetMeta meta;
        meta.id = newId("ast");
        meta.path = rel;
        fs::path metaPath = png;
        metaPath += ".meta";
        if (!write(metaPath, model::serializeAssetMeta(meta), diags, project->root)) return std::nullopt;
        created.push_back(std::move(meta));
    }
    return created;
}

bool addSpriteObject(const fs::path& projectRoot, const NewSpriteObject& request, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;

    const model::Scene* found = nullptr;
    for (const model::Scene& scene : project->scenes) {
        bool match = request.scene.empty() ? scene.id == project->settings.startScene : scene.name == request.scene;
        if (match) found = &scene;
    }
    if (!found) {
        diags.error(project->projectFile, "no scene named \"" + request.scene + "\"");
        return false;
    }

    std::vector<const model::AssetMeta*> candidates;
    for (const model::AssetMeta& asset : project->assets) {
        bool match = asset.id == request.sprite || asset.path == request.sprite ||
                     fs::path(asset.path).stem().generic_string() == request.sprite;
        if (match) candidates.push_back(&asset);
    }
    if (candidates.size() != 1) {
        diags.error(found->path, candidates.empty()
                                     ? "no imported sprite \"" + request.sprite + "\" (import it with \"gbe import\")"
                                     : "\"" + request.sprite + "\" matches several sprites; use its path or ID");
        return false;
    }
    if (request.name.empty()) {
        diags.error(found->path, "the new object needs a name");
        return false;
    }
    if (request.priority < 0 || request.priority > 3) {
        diags.error(found->path, "priority must be 0-3");
        return false;
    }

    model::Scene scene = *found;
    model::GameObject object;
    object.id = newId("obj");
    object.name = request.name;
    object.components.push_back({"Transform", newId("cmp"), {{"position", {request.x, request.y}}}});
    object.components.push_back({"SpriteRenderer", newId("cmp"),
                                 {{"frame", 0}, {"priority", request.priority}, {"sprite", candidates[0]->id}}});
    scene.objects.push_back(std::move(object));
    return write(project->root / scene.path, model::serializeScene(scene), diags, project->root);
}

bool createScript(const fs::path& projectRoot, const std::string& name, Diagnostics& diags) {
    if (!scripts::isValidScriptName(name)) {
        diags.error("scripts", "script name \"" + name +
                                   "\" must start with a capital letter and use only letters and digits, "
                                   "like PlayerController (at most 48 characters)");
        return false;
    }
    const std::string stem = scripts::fileStemFor(name);
    const fs::path header = projectRoot / "scripts" / (stem + ".hpp");
    const fs::path source = projectRoot / "scripts" / (stem + ".cpp");
    std::error_code ec;
    for (const fs::path& path : {header, source}) {
        if (fs::exists(path, ec)) {
            diags.error(relativeGenericPath(path, projectRoot),
                        "already exists; files in scripts/ are yours, so they are never overwritten");
            return false;
        }
    }
    TemplateVars vars = {{"name", name}, {"file_stem", stem}};
    return write(header, renderTemplate("scaffold/script_hpp.tmpl", vars), diags, projectRoot) &&
           write(source, renderTemplate("scaffold/script_cpp.tmpl", vars), diags, projectRoot);
}

bool addScriptComponent(const fs::path& projectRoot, const std::string& objectName, const std::string& script,
                        const std::string& sceneName, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;
    const model::Scene* found = nullptr;
    for (const model::Scene& scene : project->scenes) {
        bool match = sceneName.empty() ? scene.id == project->settings.startScene : scene.name == sceneName;
        if (match) found = &scene;
    }
    if (!found) {
        diags.error(project->projectFile, "no scene named \"" + sceneName + "\"");
        return false;
    }
    bool known = false;
    for (const scripts::ScriptInfo& info : scripts::scanProject(project->root, diags)) known = known || info.name == script;
    if (!known) {
        diags.error("scripts", "no script \"" + script + "\" (scripts/" + scripts::fileStemFor(script) +
                                   ".hpp with \"struct " + script + "\"); create it with \"gbe new-script\"");
        return false;
    }
    model::Scene scene = *found;
    std::vector<model::GameObject*> matches;
    for (model::GameObject& object : scene.objects) {
        if (object.name == objectName) matches.push_back(&object);
    }
    if (matches.size() != 1) {
        diags.error(scene.path, matches.empty() ? "no object named \"" + objectName + "\""
                                                : "several objects are named \"" + objectName + "\"");
        return false;
    }
    for (const model::Component& c : matches[0]->components) {
        if (c.type == "Script" && c.fields.value("script", "") == script) {
            diags.error(scene.path, "\"" + objectName + "\" already has the script " + script);
            return false;
        }
    }
    matches[0]->components.push_back(
        {"Script", newId("cmp"), {{"properties", nlohmann::json::object()}, {"script", script}}});
    return write(project->root / scene.path, model::serializeScene(scene), diags, project->root);
}

}  // namespace gbe::codegen
