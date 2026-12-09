#include "gbe/model/project.hpp"

#include <algorithm>
#include <initializer_list>
#include <map>

#include "gbe/common/files.hpp"
#include "gbe/common/ids.hpp"
#include "gbe/common/json_writer.hpp"

namespace fs = std::filesystem;

namespace gbe::model {
namespace {

using nlohmann::json;

// --- Strict reading helpers ---------------------------------------------------
// `where` describes the place inside the file for messages, e.g. `object "Player"`.

std::optional<json> parseJson(std::string_view text, const std::string& file, Diagnostics& diags) {
    try {
        return json::parse(text);
    } catch (const json::parse_error& e) {
        // nlohmann's message starts with "[json.exception.parse_error.101] "; drop that part.
        std::string message = e.what();
        if (size_t end = message.find("] "); end != std::string::npos) message = message.substr(end + 2);
        diags.error(file, "not valid JSON: " + message);
        return std::nullopt;
    }
}

// Project files never contain binary floating-point numbers (D-005): they would
// make results differ between computers. Decimal values are written as strings.
bool checkNoFloats(const json& value, const std::string& file, Diagnostics& diags) {
    if (value.is_number_float()) {
        diags.error(file, "decimal number " + value.dump() +
                              " found; write decimal values as strings, e.g. \"1.5\"");
        return false;
    }
    bool ok = true;
    if (value.is_structured()) {
        for (const json& child : value) ok = checkNoFloats(child, file, diags) && ok;
    }
    return ok;
}

bool checkKeys(const json& object, std::initializer_list<std::string_view> allowed, const std::string& file,
               const std::string& where, Diagnostics& diags) {
    bool ok = true;
    for (auto it = object.begin(); it != object.end(); ++it) {
        if (std::find(allowed.begin(), allowed.end(), it.key()) == allowed.end()) {
            diags.error(file, "unknown key \"" + it.key() + "\" in " + where);
            ok = false;
        }
    }
    return ok;
}

std::optional<std::string> getString(const json& object, const char* key, const std::string& file,
                                     const std::string& where, Diagnostics& diags) {
    auto it = object.find(key);
    if (it == object.end()) {
        diags.error(file, std::string("missing \"") + key + "\" in " + where);
        return std::nullopt;
    }
    if (!it->is_string()) {
        diags.error(file, std::string("\"") + key + "\" in " + where + " must be text");
        return std::nullopt;
    }
    return it->get<std::string>();
}

std::optional<long long> getInt(const json& object, const char* key, const std::string& file,
                                const std::string& where, Diagnostics& diags) {
    auto it = object.find(key);
    if (it == object.end()) {
        diags.error(file, std::string("missing \"") + key + "\" in " + where);
        return std::nullopt;
    }
    if (!it->is_number_integer()) {
        diags.error(file, std::string("\"") + key + "\" in " + where + " must be a whole number");
        return std::nullopt;
    }
    return it->get<long long>();
}

std::optional<std::string> getId(const json& object, const char* prefix, const std::string& file,
                                 const std::string& where, Diagnostics& diags) {
    auto id = getString(object, "id", file, where, diags);
    if (!id) return std::nullopt;
    if (!isValidId(*id, prefix)) {
        diags.error(file, "\"" + *id + "\" in " + where + " is not a valid ID (expected " + prefix +
                              "_ followed by 16 hex digits)");
        return std::nullopt;
    }
    return id;
}

// Checks "format" and "formatVersion", the first two things every file states.
bool checkFormat(const json& root, const char* format, int version, const std::string& file, Diagnostics& diags) {
    auto actualFormat = getString(root, "format", file, "the file", diags);
    auto actualVersion = getInt(root, "formatVersion", file, "the file", diags);
    if (!actualFormat || !actualVersion) return false;
    if (*actualFormat != format) {
        diags.error(file, "\"format\" is \"" + *actualFormat + "\", expected \"" + format + "\"");
        return false;
    }
    if (*actualVersion > version) {
        diags.error(file, "formatVersion " + std::to_string(*actualVersion) +
                              " was written by a newer engine version (this one reads up to " +
                              std::to_string(version) + ")");
        return false;
    }
    if (*actualVersion < 1) {
        diags.error(file, "formatVersion must be 1 or higher");
        return false;
    }
    return true;
}

std::optional<json> parseRoot(std::string_view text, const std::string& file, Diagnostics& diags) {
    auto root = parseJson(text, file, diags);
    if (!root) return std::nullopt;
    if (!root->is_object()) {
        diags.error(file, "the file must contain a JSON object ({ ... })");
        return std::nullopt;
    }
    if (!checkNoFloats(*root, file, diags)) return std::nullopt;
    return root;
}

bool isHexColor(std::string_view text) {
    if (text.size() != 7 || text[0] != '#') return false;
    for (char c : text.substr(1)) {
        bool hex = (c >= '0' && c <= '9') || (c >= 'A' && c <= 'F') || (c >= 'a' && c <= 'f');
        if (!hex) return false;
    }
    return true;
}

std::optional<GameObject> parseObject(const json& value, const std::string& file, Diagnostics& diags) {
    if (!value.is_object()) {
        diags.error(file, "every entry of \"objects\" must be an object");
        return std::nullopt;
    }
    std::string where = "an object";
    if (auto name = value.find("name"); name != value.end() && name->is_string()) {
        where = "object \"" + name->get<std::string>() + "\"";
    }
    bool ok = checkKeys(value, {"components", "id", "name", "parent"}, file, where, diags);

    GameObject object;
    auto id = getId(value, "obj", file, where, diags);
    auto name = getString(value, "name", file, where, diags);
    ok = ok && id && name;
    if (id) object.id = *id;
    if (name) object.name = *name;

    auto parent = value.find("parent");
    if (parent != value.end() && parent->is_string()) {
        object.parent = parent->get<std::string>();
    } else if (parent != value.end() && !parent->is_null()) {
        diags.error(file, "\"parent\" in " + where + " must be an object ID or null");
        ok = false;
    }

    auto components = value.find("components");
    if (components == value.end() || !components->is_array()) {
        diags.error(file, "\"components\" in " + where + " must be a list");
        return std::nullopt;
    }
    for (const json& c : *components) {
        if (!c.is_object()) {
            diags.error(file, "every component in " + where + " must be an object");
            ok = false;
            continue;
        }
        auto type = getString(c, "type", file, "a component of " + where, diags);
        std::string componentWhere = (type ? *type : std::string("a component")) + " of " + where;
        auto componentId = getId(c, "cmp", file, componentWhere, diags);
        if (!type || !componentId) {
            ok = false;
            continue;
        }
        json fields = c;
        fields.erase("type");
        fields.erase("id");
        object.components.push_back({*type, *componentId, std::move(fields)});
    }
    if (!ok) return std::nullopt;
    return object;
}

}  // namespace

// --- Scene ----------------------------------------------------------------------

std::optional<Scene> parseScene(std::string_view text, const std::string& file, Diagnostics& diags) {
    auto root = parseRoot(text, file, diags);
    if (!root) return std::nullopt;
    if (!checkFormat(*root, "gbe.scene", kSceneFormatVersion, file, diags)) return std::nullopt;

    bool ok = checkKeys(*root,
                        {"backgroundColor", "backgroundTilemap", "format", "formatVersion", "id", "name",
                         "objects", "profile", "videoMode"},
                        file, "the scene", diags);
    Scene scene;
    scene.path = file;
    auto id = getId(*root, "scn", file, "the scene", diags);
    auto name = getString(*root, "name", file, "the scene", diags);
    auto profile = getString(*root, "profile", file, "the scene", diags);
    auto videoMode = getInt(*root, "videoMode", file, "the scene", diags);
    auto background = getString(*root, "backgroundColor", file, "the scene", diags);
    ok = ok && id && name && profile && videoMode && background;
    if (!ok) return std::nullopt;

    scene.id = *id;
    scene.name = *name;
    scene.profile = *profile;
    if (*videoMode < 0 || *videoMode > 5) {
        diags.error(file, "\"videoMode\" must be 0-5 (the GBA has six video modes)");
        return std::nullopt;
    }
    scene.videoMode = static_cast<int>(*videoMode);
    if (!isHexColor(*background)) {
        diags.error(file, "\"backgroundColor\" must look like \"#5890D0\" (# and 6 hex digits)");
        return std::nullopt;
    }
    scene.backgroundColor = *background;
    auto tilemap = root->find("backgroundTilemap");
    if (tilemap != root->end() && !tilemap->is_null()) {
        if (!tilemap->is_string()) {
            diags.error(file, "\"backgroundTilemap\" must be an asset ID or null");
            return std::nullopt;
        }
        const std::string tid = tilemap->get<std::string>();
        if (!tid.empty()) {
            if (!isValidId(tid, "ast")) {
                diags.error(file, "\"backgroundTilemap\" is not a valid asset ID");
                return std::nullopt;
            }
            scene.backgroundTilemap = tid;
        }
    }

    auto objects = root->find("objects");
    if (objects == root->end() || !objects->is_array()) {
        diags.error(file, "\"objects\" must be a list");
        return std::nullopt;
    }
    for (const json& value : *objects) {
        auto object = parseObject(value, file, diags);
        if (!object) {
            ok = false;
            continue;
        }
        scene.objects.push_back(std::move(*object));
    }
    if (!ok) return std::nullopt;
    return scene;
}

std::string serializeScene(const Scene& scene) {
    json objects = json::array();
    for (const GameObject& object : scene.objects) {
        json components = json::array();
        for (const Component& component : object.components) {
            json c = component.fields.is_object() ? component.fields : json::object();
            c["type"] = component.type;
            c["id"] = component.id;
            components.push_back(std::move(c));
        }
        objects.push_back({{"components", std::move(components)},
                           {"id", object.id},
                           {"name", object.name},
                           {"parent", object.parent ? json(*object.parent) : json(nullptr)}});
    }
    json root = {{"backgroundColor", scene.backgroundColor},
                 {"format", "gbe.scene"},
                 {"formatVersion", kSceneFormatVersion},
                 {"id", scene.id},
                 {"name", scene.name},
                 {"objects", std::move(objects)},
                 {"profile", scene.profile},
                 {"videoMode", scene.videoMode}};
    if (scene.backgroundTilemap) root["backgroundTilemap"] = *scene.backgroundTilemap;
    return writeCanonicalJson(root);
}

// --- Project settings -------------------------------------------------------------

std::optional<ProjectSettings> parseProjectSettings(std::string_view text, const std::string& file,
                                                    Diagnostics& diags) {
    auto root = parseRoot(text, file, diags);
    if (!root) return std::nullopt;
    if (!checkFormat(*root, "gbe.project", kProjectFormatVersion, file, diags)) return std::nullopt;
    bool ok = checkKeys(*root, {"format", "formatVersion", "name", "romTitle", "startScene"}, file,
                        "the project", diags);
    auto name = getString(*root, "name", file, "the project", diags);
    auto romTitle = getString(*root, "romTitle", file, "the project", diags);
    auto startScene = getString(*root, "startScene", file, "the project", diags);
    if (!ok || !name || !romTitle || !startScene) return std::nullopt;
    if (!isValidRomTitle(*romTitle)) {
        diags.error(file, "\"romTitle\" must be 1-12 characters, only A-Z, 0-9 and _ (it goes into the ROM header)");
        return std::nullopt;
    }
    return ProjectSettings{*name, *romTitle, *startScene};
}

std::string serializeProjectSettings(const ProjectSettings& settings) {
    json root = {{"format", "gbe.project"},
                 {"formatVersion", kProjectFormatVersion},
                 {"name", settings.name},
                 {"romTitle", settings.romTitle},
                 {"startScene", settings.startScene}};
    return writeCanonicalJson(root);
}

// --- Asset sidecar ----------------------------------------------------------------

std::optional<AssetMeta> parseAssetMeta(std::string_view text, const std::string& file, Diagnostics& diags) {
    auto root = parseRoot(text, file, diags);
    if (!root) return std::nullopt;
    if (!checkFormat(*root, "gbe.asset", kAssetFormatVersion, file, diags)) return std::nullopt;
    bool ok = checkKeys(*root, {"bpp", "format", "formatVersion", "frameHeight", "frameWidth", "id", "type"},
                        file, "the asset", diags);
    auto id = getId(*root, "ast", file, "the asset", diags);
    auto type = getString(*root, "type", file, "the asset", diags);
    auto bpp = getInt(*root, "bpp", file, "the asset", diags);
    if (!ok || !id || !type || !bpp) return std::nullopt;
    if (*type != "sprite") {
        diags.error(file, "asset type \"" + *type + "\" is not supported yet (only \"sprite\")");
        return std::nullopt;
    }
    if (*bpp != 4) {
        diags.error(file, "\"bpp\" must be 4 (16-color sprites); 8bpp comes later");
        return std::nullopt;
    }

    const bool hasW = root->contains("frameWidth");
    const bool hasH = root->contains("frameHeight");
    if (hasW != hasH) {
        diags.error(file, "set both \"frameWidth\" and \"frameHeight\" for a sprite sheet, or omit both "
                          "for a single-frame sprite");
        return std::nullopt;
    }
    int frameWidth = 0;
    int frameHeight = 0;
    if (hasW) {
        auto fw = getInt(*root, "frameWidth", file, "the asset", diags);
        auto fh = getInt(*root, "frameHeight", file, "the asset", diags);
        if (!fw || !fh) return std::nullopt;
        if (*fw <= 0 || *fh <= 0) {
            diags.error(file, "\"frameWidth\" and \"frameHeight\" must be positive (the size of one cell)");
            return std::nullopt;
        }
        frameWidth = static_cast<int>(*fw);
        frameHeight = static_cast<int>(*fh);
    }

    AssetMeta meta;
    meta.id = *id;
    meta.type = *type;
    meta.bpp = static_cast<int>(*bpp);
    meta.frameWidth = frameWidth;
    meta.frameHeight = frameHeight;
    return meta;
}

std::string serializeAssetMeta(const AssetMeta& meta) {
    // Omit frame size when unused so existing single-frame .meta files stay byte-identical.
    json root = {{"bpp", meta.bpp},
                 {"format", "gbe.asset"},
                 {"formatVersion", kAssetFormatVersion},
                 {"id", meta.id},
                 {"type", meta.type}};
    if (meta.hasFrameGrid()) {
        root["frameWidth"] = meta.frameWidth;
        root["frameHeight"] = meta.frameHeight;
    }
    return writeCanonicalJson(root);
}

// --- Whole project ------------------------------------------------------------------

const Scene* Project::findScene(std::string_view id) const {
    for (const Scene& scene : scenes) {
        if (scene.id == id) return &scene;
    }
    return nullptr;
}

const AssetMeta* Project::findAsset(std::string_view id) const {
    for (const AssetMeta& asset : assets) {
        if (asset.id == id) return &asset;
    }
    return nullptr;
}

namespace {

// All files below `folder` with the given extension, sorted by path so the order
// never depends on the file system.
std::vector<fs::path> filesWithExtension(const fs::path& folder, std::string_view extension) {
    std::vector<fs::path> result;
    std::error_code ec;
    if (!fs::is_directory(folder, ec)) return result;
    for (auto it = fs::recursive_directory_iterator(folder, ec); !ec && it != fs::recursive_directory_iterator();
         it.increment(ec)) {
        if (it->is_regular_file(ec) && it->path().extension() == extension) result.push_back(it->path());
    }
    std::sort(result.begin(), result.end());
    return result;
}

}  // namespace

std::optional<Project> loadProject(const fs::path& rootIn, Diagnostics& diags) {
    std::error_code ec;
    fs::path root = fs::absolute(rootIn, ec);
    if (!fs::is_directory(root, ec)) {
        diags.error(rootIn.generic_string(), "is not a folder");
        return std::nullopt;
    }

    Project project;
    project.root = root;

    // Exactly one project file in the top folder.
    std::vector<fs::path> projectFiles;
    for (const auto& entry : fs::directory_iterator(root, ec)) {
        if (entry.is_regular_file() && entry.path().extension() == ".gbeproj") projectFiles.push_back(entry.path());
    }
    if (projectFiles.size() != 1) {
        diags.error(rootIn.generic_string(), projectFiles.empty()
                                                 ? "no .gbeproj project file in this folder"
                                                 : "more than one .gbeproj file in this folder");
        return std::nullopt;
    }
    project.projectFile = projectFiles[0].filename().generic_string();

    std::string error;
    bool ok = true;
    if (auto text = readFile(projectFiles[0], error)) {
        if (auto settings = parseProjectSettings(*text, project.projectFile, diags)) {
            project.settings = *settings;
        } else {
            ok = false;
        }
    } else {
        diags.error(project.projectFile, error);
        ok = false;
    }

    for (const fs::path& path : filesWithExtension(root / "scenes", ".scene")) {
        std::string rel = relativeGenericPath(path, root);
        auto text = readFile(path, error);
        if (!text) {
            diags.error(rel, error);
            ok = false;
            continue;
        }
        if (auto scene = parseScene(*text, rel, diags)) {
            project.scenes.push_back(std::move(*scene));
        } else {
            ok = false;
        }
    }

    for (const fs::path& path : filesWithExtension(root / "assets", ".meta")) {
        std::string rel = relativeGenericPath(path, root);
        fs::path image = path;
        image.replace_extension();  // "robot.png.meta" -> "robot.png"
        auto text = readFile(path, error);
        if (!text) {
            diags.error(rel, error);
            ok = false;
            continue;
        }
        auto meta = parseAssetMeta(*text, rel, diags);
        if (!meta) {
            ok = false;
            continue;
        }
        if (!fs::is_regular_file(image, ec)) {
            diags.error(rel, "its image " + relativeGenericPath(image, root) + " is missing");
            ok = false;
            continue;
        }
        meta->path = relativeGenericPath(image, root);
        project.assets.push_back(std::move(*meta));
    }

    // Images that were copied into assets/ but never imported have no sidecar.
    for (const fs::path& image : filesWithExtension(root / "assets", ".png")) {
        fs::path meta = image;
        meta += ".meta";
        if (!fs::exists(meta, ec)) {
            diags.warning(relativeGenericPath(image, root),
                          "not imported (no .meta file next to it), so it is ignored; use \"gbe import\"");
        }
    }

    // IDs must be unique across the whole project.
    std::map<std::string, std::string> seen;  // ID -> file where it was first seen
    auto claim = [&](const std::string& id, const std::string& file) {
        auto [it, inserted] = seen.emplace(id, file);
        if (!inserted) {
            diags.error(file, "ID " + id + " is used more than once (also in " + it->second + ")");
            ok = false;
        }
    };
    for (const Scene& scene : project.scenes) {
        claim(scene.id, scene.path);
        for (const GameObject& object : scene.objects) {
            claim(object.id, scene.path);
            for (const Component& component : object.components) claim(component.id, scene.path);
        }
    }
    for (const AssetMeta& asset : project.assets) claim(asset.id, asset.path + ".meta");

    if (ok && !project.findScene(project.settings.startScene)) {
        diags.error(project.projectFile,
                    "\"startScene\" " + project.settings.startScene + " is not the ID of any scene in scenes/");
        ok = false;
    }
    if (!ok) return std::nullopt;
    return project;
}

std::string defaultRomTitle(std::string_view projectName) {
    std::string title;
    for (char c : projectName) {
        if (title.size() == 12) break;
        if (c >= 'a' && c <= 'z') {
            title += static_cast<char>(c - 'a' + 'A');
        } else if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
            title += c;
        } else if (!title.empty() && title.back() != '_') {
            title += '_';
        }
    }
    while (!title.empty() && title.back() == '_') title.pop_back();
    return title.empty() ? "GAME" : title;
}

bool isValidRomTitle(std::string_view title) {
    if (title.empty() || title.size() > 12) return false;
    for (char c : title) {
        bool ok = (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
        if (!ok) return false;
    }
    return true;
}

}  // namespace gbe::model
