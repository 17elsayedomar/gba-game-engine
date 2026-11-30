#pragma once
// =============================================================================
// Build IR ("intermediate representation"): the project after every decision
// has been made — references resolved, positions computed, sprite entries,
// tiles and palette banks assigned, images converted.
//
// Lowering (lowering.cpp) builds it and reports every user error. Emitting
// (emit.cpp) only prints it. Keeping the two apart keeps the templates simple
// and makes the decisions testable without looking at C++ text.
// =============================================================================

#include <optional>
#include <string>
#include <vector>

#include "gbe/assets/sprite_converter.hpp"
#include "gbe/common/diagnostics.hpp"
#include "gbe/model/project.hpp"

namespace gbe::codegen {

struct SpriteAssetIR {
    std::string id;             // "ast_..."
    std::string name;           // file name without extension: "robot"
    std::string path;           // project-relative: "assets/robot.png"
    std::string ident;          // C++ name: "robot" -> robot_tiles, robot_palette
    std::string tileCountName;  // "kRobotTileCount"
    assets::ConvertedSprite data;
};

// Where one asset's graphics go in one scene.
struct AssetPlacement {
    int asset = 0;      // index into BuildIR::assets
    int firstTile = 0;  // first 8x8 tile in sprite VRAM
    int bank = 0;       // sprite palette bank 0-15
};

struct SpriteIR {
    int oamIndex = 0;  // sprite entry 0-127
    int placement = 0;  // index into SceneIR::placements
    int priority = 1;
};

struct ObjectIR {
    std::string name;
    int x = 0;  // screen position in pixels (parents already added)
    int y = 0;
    std::optional<std::string> parentName;
    std::optional<SpriteIR> sprite;
};

struct SceneIR {
    std::string id;
    std::string name;
    std::string ident;  // "main" -> namespace gen::scene_main, gen_scene_main.cpp
    int videoMode = 0;
    std::string backgroundHex;  // "#5890D0" as written in the scene
    int red5 = 0, green5 = 0, blue5 = 0;  // background color in GBA levels 0-31
    std::vector<AssetPlacement> placements;  // in order of first use
    std::vector<ObjectIR> objects;           // in hierarchy order
    bool usesSprites() const { return !placements.empty(); }
};

struct BuildIR {
    std::string projectName;
    std::string romTitle;
    std::vector<SpriteAssetIR> assets;  // sorted by path
    std::vector<SceneIR> scenes;        // sorted by scene file path
    int startScene = 0;                 // index into scenes
    std::vector<std::string> modules;   // runtime modules, e.g. {"core", "sprites"}
};

// Checks the project and makes all build decisions. Returns nothing (and adds
// errors to `diags`) if the project cannot be built.
std::optional<BuildIR> lowerProject(const model::Project& project, Diagnostics& diags);

}  // namespace gbe::codegen
