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
#include "gbe/assets/tilemap_converter.hpp"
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
    int frame = 0;  // starting frame index into the asset's sheet (0 = first)
};

// One script property's value for one object.
struct PropertyValueIR {
    std::string name;        // "speed"
    std::string expression;  // C++: "gbe::fixed::from_raw(576)", "3", "true"
    std::string text;        // readable: "2.25"
    bool isDefault = true;   // not set in the scene: the script's default
};

// One Script component: a copy of the script's struct for this object.
struct ScriptUseIR {
    int script = 0;        // index into BuildIR::scripts
    std::string instance;  // C++ variable: "player_player_controller"
    std::vector<PropertyValueIR> values;  // every property, in the script's order
};

// BoxCollider baked onto an Object (M2.4). Absent means col_w/col_h stay 0.
struct ColliderIR {
    int width = 0;
    int height = 0;
    int offsetX = 0;
    int offsetY = 0;
    bool solid = true;
    bool isStatic = false;
};

// SpriteAnimator baked onto an Object (M3.2). Absent means anim_hold stays 0.
struct AnimatorIR {
    int hold = 4;     // game frames per picture (≥ 1)
    int mode = 0;     // 0 loop, 1 ping-pong, 2 once (gbe::animation::Mode)
    bool playing = true;
};

struct ObjectIR {
    std::string name;
    int index = 0;   // entry in the scene's objects[] table (= hierarchy order)
    int x = 0;       // screen position in pixels (parents already added)
    int y = 0;
    int localX = 0;  // Transform position, relative to the parent
    int localY = 0;
    std::optional<std::string> parentName;
    std::vector<int> ancestors;  // objects[] entries of the parent, grandparent, ...
    std::optional<SpriteIR> sprite;
    std::optional<ColliderIR> collider;
    std::optional<AnimatorIR> animator;
    std::vector<ScriptUseIR> scripts;
};

struct ScriptIR {
    std::string name;     // "PlayerController"
    std::string header;   // "scripts/player_controller.hpp"
};

// One scene's Mode 0 BG0 tilemap (M3.1), converted from a PNG asset.
struct TilemapIR {
    std::string assetName;  // file stem for comments
    std::string ident;      // C++ prefix: e.g. "bg_checker"
    assets::ConvertedTilemap data;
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
    std::vector<int> scriptsUsed;            // BuildIR::scripts indexes used here, sorted
    std::optional<TilemapIR> tilemap;
    bool usesSprites() const { return !placements.empty(); }
    bool usesScripts() const { return !scriptsUsed.empty(); }
    bool usesTilemap() const { return tilemap.has_value(); }
    bool usesColliders() const {
        for (const ObjectIR& o : objects) {
            if (o.collider) return true;
        }
        return false;
    }
    bool usesAnimators() const {
        for (const ObjectIR& o : objects) {
            if (o.animator) return true;
        }
        return false;
    }
};

struct BuildIR {
    std::string projectName;
    std::string romTitle;
    std::vector<SpriteAssetIR> assets;  // sorted by path
    std::vector<ScriptIR> scripts;      // scripts used by any scene, sorted by name
    std::vector<SceneIR> scenes;        // sorted by scene file path
    int startScene = 0;                 // index into scenes
    std::vector<std::string> modules;   // runtime modules, e.g. {"core", "input", "sprites"}
    bool usesScripts() const { return !scripts.empty(); }
};

// Checks the project and makes all build decisions. Returns nothing (and adds
// errors to `diags`) if the project cannot be built.
std::optional<BuildIR> lowerProject(const model::Project& project, Diagnostics& diags);

}  // namespace gbe::codegen
