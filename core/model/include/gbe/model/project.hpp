#pragma once
// =============================================================================
// The project model: what is stored in a game project's files (D-005).
//
//   MyGame.gbeproj        project settings (name, ROM title, start scene)
//   scenes/*.scene        scenes: objects and their components
//   assets/*.png.meta     one sidecar per imported image: its ID and import settings
//
// Loading is strict: unknown keys, wrong types and decimal numbers are errors,
// so a typo such as "postion" is reported instead of silently ignored.
// Saving writes canonical JSON, so load -> save gives back the same bytes.
//
// Component fields are kept as JSON here; what each component type means is
// decided later, when the project is lowered for code generation.
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gbe/common/diagnostics.hpp"
#include "nlohmann/json.hpp"

namespace gbe::model {

inline constexpr int kProjectFormatVersion = 1;
inline constexpr int kSceneFormatVersion = 1;
inline constexpr int kAssetFormatVersion = 1;

struct Component {
    std::string type;       // "Transform", "SpriteRenderer", ...
    std::string id;         // "cmp_..."
    nlohmann::json fields;  // every other key of the component, as an object
};

struct GameObject {
    std::string id;  // "obj_..."
    std::string name;
    std::optional<std::string> parent;  // ID of the parent object, if any
    std::vector<Component> components;
};

struct Scene {
    std::string id;  // "scn_..."
    std::string name;
    std::string profile = "tiled2d";  // rendering profile (D-014)
    int videoMode = 0;
    std::string backgroundColor = "#000000";  // "#RRGGBB"
    // Optional imported PNG (asset ID) drawn as Mode 0 BG0 tilemap behind sprites (M3.1).
    std::optional<std::string> backgroundTilemap;
    std::vector<GameObject> objects;          // in hierarchy order

    std::string path;  // project-relative file path; not stored in the file
};

struct AssetMeta {
    std::string id;  // "ast_..."
    std::string type = "sprite";
    int bpp = 4;  // bits per pixel; only 4 is supported so far
    // Optional sprite-sheet grid. Both 0 = the whole PNG is one frame (usual case).
    // Both set = cut the PNG into cells of that size (row-major). Frame count comes
    // from the image size ÷ cell size; it is not stored in the .meta.
    int frameWidth = 0;
    int frameHeight = 0;

    std::string path;  // project-relative path of the image; not stored in the file

    bool hasFrameGrid() const { return frameWidth > 0 && frameHeight > 0; }
};

struct ProjectSettings {
    std::string name;
    std::string romTitle;    // ROM header title: 1-12 characters A-Z, 0-9, _
    std::string startScene;  // scene ID
};

struct Project {
    std::filesystem::path root;  // project folder (absolute)
    std::string projectFile;     // e.g. "MyGame.gbeproj"
    ProjectSettings settings;
    std::vector<Scene> scenes;      // sorted by file path
    std::vector<AssetMeta> assets;  // sorted by image path

    const Scene* findScene(std::string_view id) const;
    const AssetMeta* findAsset(std::string_view id) const;
};

// --- Single files -------------------------------------------------------------
// `file` is only used in error messages.
std::optional<Scene> parseScene(std::string_view text, const std::string& file, Diagnostics& diags);
std::string serializeScene(const Scene& scene);

std::optional<ProjectSettings> parseProjectSettings(std::string_view text, const std::string& file,
                                                    Diagnostics& diags);
std::string serializeProjectSettings(const ProjectSettings& settings);

std::optional<AssetMeta> parseAssetMeta(std::string_view text, const std::string& file, Diagnostics& diags);
std::string serializeAssetMeta(const AssetMeta& meta);

// --- Whole project ------------------------------------------------------------
// Finds the single *.gbeproj in `root`, all scenes/**/*.scene and all
// assets/**/*.meta, and checks that IDs are unique and the start scene exists.
std::optional<Project> loadProject(const std::filesystem::path& root, Diagnostics& diags);

// "My Game!" -> "MY_GAME": a valid default ROM title (at most 12 characters).
std::string defaultRomTitle(std::string_view projectName);
bool isValidRomTitle(std::string_view title);

}  // namespace gbe::model
