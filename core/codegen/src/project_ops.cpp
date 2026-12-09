#include "gbe/codegen/project_ops.hpp"

#include <algorithm>
#include <cctype>
#include <sstream>
#include <vector>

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

bool isValidAssetStem(const std::string& name) {
    if (name.empty() || name.size() > 64) return false;
    for (char c : name) {
        if (!(std::isalnum(static_cast<unsigned char>(c)) || c == '_' || c == '-')) return false;
    }
    return true;
}

// Folder relative to assets/ ("" = root). No leading/trailing '/', no "..".
bool isValidAssetSubfolder(const std::string& folder) {
    if (folder.empty()) return true;
    if (folder.front() == '/' || folder.back() == '/') return false;
    size_t start = 0;
    while (start <= folder.size()) {
        size_t end = folder.find('/', start);
        if (end == std::string::npos) end = folder.size();
        std::string part = folder.substr(start, end - start);
        if (part.empty() || part == "." || part == ".." || !isValidAssetStem(part)) return false;
        if (end == folder.size()) break;
        start = end + 1;
    }
    return true;
}

const model::AssetMeta* findAssetRef(const model::Project& project, const std::string& sprite,
                                     Diagnostics& diags) {
    std::vector<const model::AssetMeta*> candidates;
    for (const model::AssetMeta& asset : project.assets) {
        bool match = asset.id == sprite || asset.path == sprite ||
                     fs::path(asset.path).stem().generic_string() == sprite;
        if (match) candidates.push_back(&asset);
    }
    if (candidates.size() != 1) {
        diags.error(project.projectFile,
                    candidates.empty() ? "no imported sprite \"" + sprite + "\""
                                       : "\"" + sprite + "\" matches several sprites; use its path or ID");
        return nullptr;
    }
    return candidates[0];
}

// Objects that still use this asset ID (for a clear delete error).
std::vector<std::string> assetUsers(const model::Project& project, const std::string& assetId) {
    std::vector<std::string> users;
    for (const model::Scene& scene : project.scenes) {
        for (const model::GameObject& object : scene.objects) {
            for (const model::Component& c : object.components) {
                if (c.type != "SpriteRenderer") continue;
                auto sprite = c.fields.find("sprite");
                if (sprite != c.fields.end() && sprite->is_string() && sprite->get<std::string>() == assetId) {
                    users.push_back(object.name + " in " + scene.name);
                }
            }
        }
    }
    return users;
}

bool renameFiles(const fs::path& fromPng, const fs::path& toPng, Diagnostics& diags, const fs::path& root) {
    std::error_code ec;
    fs::path fromMeta = fromPng;
    fromMeta += ".meta";
    fs::path toMeta = toPng;
    toMeta += ".meta";
    if (fs::exists(toPng, ec) || fs::exists(toMeta, ec)) {
        diags.error(relativeGenericPath(toPng, root), "already exists");
        return false;
    }
    fs::create_directories(toPng.parent_path(), ec);
    if (ec) {
        diags.error(relativeGenericPath(toPng.parent_path(), root), "could not create folder: " + ec.message());
        return false;
    }
    fs::rename(fromPng, toPng, ec);
    if (ec) {
        diags.error(relativeGenericPath(fromPng, root), "could not move/rename: " + ec.message());
        return false;
    }
    fs::rename(fromMeta, toMeta, ec);
    if (ec) {
        // Best effort: put the PNG back so the project is not half-broken.
        std::error_code undo;
        fs::rename(toPng, fromPng, undo);
        diags.error(relativeGenericPath(fromMeta, root), "could not move/rename .meta: " + ec.message());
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
    // Legal GBA sizes must convert (colors, etc.). Oversized sheets may still be
    // imported for Unpack / frameWidth+frameHeight — they stay out of the ROM
    // until a scene uses a convertible form.
    auto loaded = assets::loadPng(image, display, diags);
    if (!loaded) return std::nullopt;
    if (assets::objSizeFor(loaded->width, loaded->height)) {
        if (!assets::convertSprite4bpp(*loaded, display, diags)) return std::nullopt;
    } else {
        diags.warning(display, std::to_string(loaded->width) + "x" + std::to_string(loaded->height) +
                                   " is not a GBA sprite size; imported as a sheet. Unpack it or set "
                                   "frameWidth/frameHeight in its .meta before placing it in a scene.");
    }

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
    const model::AssetMeta* sourcePtr = findAssetRef(*project, sprite, diags);
    if (!sourcePtr) return std::nullopt;
    const model::AssetMeta& source = *sourcePtr;
    const std::string display = source.path;
    auto image = assets::loadPng(project->root / source.path, display, diags);
    if (!image) return std::nullopt;
    auto cells = assets::unpackGrid(*image, cellWidth, cellHeight, display, diags);
    if (!cells) return std::nullopt;

    // Check conversion and destinations before writing anything. Cells land next
    // to the sheet so a folder of sheets stays tidy.
    const std::string stem = fs::path(source.path).stem().generic_string();
    const fs::path outFolder = (project->root / source.path).parent_path();
    std::vector<fs::path> destinations;
    destinations.reserve(cells->size());
    for (const assets::UnpackedCell& cell : *cells) {
        const std::string cellWhere =
            display + " cell " + std::to_string(cell.index) + " (" + std::to_string(cell.column) + "," +
            std::to_string(cell.row) + ")";
        if (!assets::convertSprite4bpp(cell.image, cellWhere, diags)) return std::nullopt;

        const fs::path png = outFolder / (stem + "_" + std::to_string(cell.index) + ".png");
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

bool deleteAsset(const fs::path& projectRoot, const std::string& sprite, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;
    const model::AssetMeta* asset = findAssetRef(*project, sprite, diags);
    if (!asset) return false;

    std::vector<std::string> users = assetUsers(*project, asset->id);
    if (!users.empty()) {
        std::string list = users[0];
        for (size_t i = 1; i < users.size() && i < 4; ++i) list += ", " + users[i];
        if (users.size() > 4) list += ", …";
        diags.error(asset->path, "still used by " + list + "; remove it from the scene first");
        return false;
    }

    std::error_code ec;
    const fs::path png = project->root / asset->path;
    fs::path meta = png;
    meta += ".meta";
    fs::remove(png, ec);
    if (ec) {
        diags.error(asset->path, "could not delete: " + ec.message());
        return false;
    }
    fs::remove(meta, ec);
    if (ec) {
        diags.error(relativeGenericPath(meta, project->root), "could not delete: " + ec.message());
        return false;
    }
    return true;
}

std::optional<model::AssetMeta> renameAsset(const fs::path& projectRoot, const std::string& sprite,
                                            const std::string& newStem, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return std::nullopt;
    const model::AssetMeta* asset = findAssetRef(*project, sprite, diags);
    if (!asset) return std::nullopt;
    if (!isValidAssetStem(newStem)) {
        diags.error(asset->path, "new name \"" + newStem +
                                     "\" must be 1-64 characters: letters, digits, _ and - only");
        return std::nullopt;
    }
    if (fs::path(asset->path).stem().generic_string() == newStem) {
        return *asset;  // already that name
    }

    const fs::path fromPng = project->root / asset->path;
    const fs::path toPng = fromPng.parent_path() / (newStem + ".png");
    if (!renameFiles(fromPng, toPng, diags, project->root)) return std::nullopt;

    model::AssetMeta updated = *asset;
    updated.path = relativeGenericPath(toPng, project->root);
    return updated;
}

std::optional<model::AssetMeta> moveAsset(const fs::path& projectRoot, const std::string& sprite,
                                          const std::string& folder, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return std::nullopt;
    const model::AssetMeta* asset = findAssetRef(*project, sprite, diags);
    if (!asset) return std::nullopt;
    if (!isValidAssetSubfolder(folder)) {
        diags.error(asset->path, "folder \"" + folder +
                                     "\" must be under assets/ with letter/digit/_/- segments (no ..)");
        return std::nullopt;
    }

    const fs::path fromPng = project->root / asset->path;
    const fs::path destDir = folder.empty() ? project->root / "assets" : project->root / "assets" / folder;
    const fs::path toPng = destDir / fromPng.filename();
    if (fs::absolute(fromPng).lexically_normal() == fs::absolute(toPng).lexically_normal()) {
        return *asset;  // already there
    }
    if (!renameFiles(fromPng, toPng, diags, project->root)) return std::nullopt;

    model::AssetMeta updated = *asset;
    updated.path = relativeGenericPath(toPng, project->root);
    return updated;
}

bool createAssetFolder(const fs::path& projectRoot, const std::string& folder, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;
    if (folder.empty() || !isValidAssetSubfolder(folder)) {
        diags.error(project->projectFile, "folder \"" + folder +
                                              "\" must be under assets/ with letter/digit/_/- segments (no ..)");
        return false;
    }
    std::error_code ec;
    const fs::path path = project->root / "assets" / folder;
    if (fs::exists(path, ec)) {
        if (fs::is_directory(path, ec)) return true;
        diags.error(relativeGenericPath(path, project->root), "exists and is not a folder");
        return false;
    }
    fs::create_directories(path, ec);
    if (ec) {
        diags.error(relativeGenericPath(path, project->root), "could not create folder: " + ec.message());
        return false;
    }
    return true;
}

bool deleteAssetFolder(const fs::path& projectRoot, const std::string& folder, Diagnostics& diags) {
    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;
    if (folder.empty() || !isValidAssetSubfolder(folder)) {
        diags.error(project->projectFile, "folder \"" + folder + "\" is not a valid assets/ subfolder");
        return false;
    }
    std::error_code ec;
    const fs::path path = project->root / "assets" / folder;
    const std::string rel = relativeGenericPath(path, project->root);
    if (!fs::is_directory(path, ec)) {
        diags.error(rel, "is not a folder");
        return false;
    }
    if (!fs::is_empty(path, ec)) {
        diags.error(rel, "is not empty; move or delete its contents first");
        return false;
    }
    fs::remove(path, ec);
    if (ec) {
        diags.error(rel, "could not delete: " + ec.message());
        return false;
    }
    return true;
}

std::vector<std::string> listAssetFolders(const fs::path& projectRoot) {
    std::vector<std::string> folders;
    std::error_code ec;
    const fs::path assets = fs::absolute(projectRoot, ec) / "assets";
    if (!fs::is_directory(assets, ec)) return folders;
    for (auto it = fs::recursive_directory_iterator(assets, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (!it->is_directory(ec)) continue;
        folders.push_back(relativeGenericPath(it->path(), fs::absolute(projectRoot, ec)));
    }
    std::sort(folders.begin(), folders.end());
    return folders;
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

namespace {

// Copy every regular file under `from` into `to`, preserving relative paths.
// Skips build artifacts. Returns false after reporting the first I/O error.
bool copyTree(const fs::path& from, const fs::path& to, Diagnostics& diags, const fs::path& displayRoot) {
    std::error_code ec;
    if (!fs::exists(from, ec)) {
        diags.error(relativeGenericPath(from, displayRoot), "not found");
        return false;
    }
    std::vector<fs::path> files;
    for (const fs::directory_entry& entry : fs::recursive_directory_iterator(from, ec)) {
        if (ec) {
            diags.error(relativeGenericPath(from, displayRoot), ec.message());
            return false;
        }
        if (!entry.is_regular_file(ec)) continue;
        const fs::path rel = fs::relative(entry.path(), from, ec);
        if (ec) {
            diags.error(entry.path().generic_string(), ec.message());
            return false;
        }
        const std::string name = rel.generic_string();
        if (name.find("build/") != std::string::npos || name.rfind("build/", 0) == 0) continue;
        if (rel.extension() == ".o" || rel.extension() == ".d" || rel.extension() == ".gba" ||
            rel.extension() == ".elf" || rel.extension() == ".map" || rel.extension() == ".sav") {
            continue;
        }
        files.push_back(rel);
    }
    std::sort(files.begin(), files.end());
    for (const fs::path& rel : files) {
        const fs::path dest = to / rel;
        fs::create_directories(dest.parent_path(), ec);
        if (ec) {
            diags.error(relativeGenericPath(dest, to), ec.message());
            return false;
        }
        fs::copy_file(from / rel, dest, fs::copy_options::overwrite_existing, ec);
        if (ec) {
            diags.error(relativeGenericPath(dest, to), "could not copy: " + ec.message());
            return false;
        }
    }
    return true;
}

// Point the Makefile at the exported local runtime/ folder.
std::string makefileForExport(const std::string& makefile) {
    std::istringstream in(makefile);
    std::ostringstream out;
    std::string line;
    bool replaced = false;
    while (std::getline(in, line)) {
        if (!replaced && line.rfind("GBE_RUNTIME", 0) == 0) {
            out << "GBE_RUNTIME ?= runtime\n";
            replaced = true;
        } else {
            out << line << '\n';
        }
    }
    if (!replaced) out << "GBE_RUNTIME ?= runtime\n";
    return out.str();
}

bool directoryIsEmpty(const fs::path& folder, std::error_code& ec) {
    if (!fs::exists(folder, ec)) return true;
    if (!fs::is_directory(folder, ec)) return false;
    return fs::directory_iterator(folder, ec) == fs::directory_iterator{};
}

}  // namespace

bool exportSource(const fs::path& projectRootIn, const fs::path& outDirIn, const fs::path& engineRuntime,
                  Diagnostics& diags) {
    std::error_code ec;
    const fs::path projectRoot = fs::absolute(projectRootIn, ec).lexically_normal();
    const fs::path outDir = fs::absolute(outDirIn, ec).lexically_normal();
    const std::string outDisplay = outDirIn.generic_string();

    if (!fs::is_regular_file(engineRuntime / "include" / "gbe" / "core.hpp", ec)) {
        diags.error(engineRuntime.generic_string(), "is not the engine's runtime folder (include/gbe/core.hpp missing)");
        return false;
    }

    auto project = model::loadProject(projectRoot, diags);
    if (!project) return false;

    if (outDir == projectRoot || isInside(outDir, projectRoot)) {
        diags.error(outDisplay, "export folder must not be inside the project (pick an empty folder elsewhere)");
        return false;
    }
    if (fs::exists(outDir, ec) && !directoryIsEmpty(outDir, ec)) {
        diags.error(outDisplay, "not an empty folder (export only writes into a new or empty directory)");
        return false;
    }
    if (ec) {
        diags.error(outDisplay, ec.message());
        return false;
    }

    // Fresh generated/ in the project, then copy that snapshot.
    if (!generateProject(projectRoot, diags)) return false;

    fs::create_directories(outDir, ec);
    if (ec) {
        diags.error(outDisplay, "could not create the folder: " + ec.message());
        return false;
    }

    for (const char* required : {"main.cpp", "Makefile"}) {
        if (!fs::is_regular_file(projectRoot / required, ec)) {
            diags.error(required, "missing from the project; cannot export");
            return false;
        }
    }
    if (!fs::is_directory(projectRoot / "generated", ec)) {
        diags.error("generated/", "missing after generate; cannot export");
        return false;
    }

    std::string makefileError;
    auto makefileText = readFile(projectRoot / "Makefile", makefileError);
    if (!makefileText) {
        diags.error("Makefile", makefileError);
        return false;
    }
    if (!write(outDir / "Makefile", makefileForExport(*makefileText), diags, outDir)) return false;

    fs::copy_file(projectRoot / "main.cpp", outDir / "main.cpp", fs::copy_options::overwrite_existing, ec);
    if (ec) {
        diags.error("main.cpp", "could not copy: " + ec.message());
        return false;
    }

    if (fs::is_directory(projectRoot / "scripts", ec)) {
        if (!copyTree(projectRoot / "scripts", outDir / "scripts", diags, projectRoot)) return false;
    } else {
        fs::create_directories(outDir / "scripts", ec);
    }
    if (!copyTree(projectRoot / "generated", outDir / "generated", diags, projectRoot)) return false;
    if (!copyTree(engineRuntime / "include", outDir / "runtime" / "include", diags, engineRuntime)) return false;
    if (!copyTree(engineRuntime / "src", outDir / "runtime" / "src", diags, engineRuntime)) return false;

    TemplateVars vars = {{"project_name", project->settings.name},
                         {"target", toIdentifier(project->settings.name)}};
    if (!write(outDir / "README.md", renderTemplate("scaffold/export_readme.tmpl", vars), diags, outDir)) return false;
    if (!write(outDir / "THIRD_PARTY_LICENSES.txt", renderTemplate("scaffold/export_licenses.tmpl", vars), diags,
               outDir)) {
        return false;
    }
    return true;
}

}  // namespace gbe::codegen
