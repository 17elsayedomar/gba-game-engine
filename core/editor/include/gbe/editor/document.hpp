#pragma once
// =============================================================================
// The editor's open project, and every change the user can make to it.
//
// This is the editor's "brain" without any window: the Qt editor only shows
// what is here and calls these functions. Because nothing here uses Qt, all of
// it is tested by plain unit tests (tests/unit/test_editor.cpp).
//
// UNDO / REDO. Every edit is one "step" on the undo list. A step stores the
// whole scene as it was before and after the edit (a "snapshot"). Undo puts the
// "before" copy back; redo puts the "after" copy back. A GBA scene is small
// (at most 128 sprites), so a copy costs a few kilobytes, and this is much
// harder to get wrong than writing an exact reverse for every kind of edit.
//
// MERGING. Dragging a sprite produces dozens of tiny moves per second, but the
// user expects ONE undo step per drag. The UI passes a "session" number: edits
// of the same kind on the same object with the same session update the last
// step instead of adding new ones. Session 0 never merges.
//
// Only the start scene is edited for now (choosing among scenes comes later).
// =============================================================================

#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <vector>

#include "gbe/assets/sprite_converter.hpp"
#include "gbe/assets/tilemap_converter.hpp"
#include "gbe/codegen/generate.hpp"
#include "gbe/common/diagnostics.hpp"
#include "gbe/model/project.hpp"
#include "gbe/scripts/scripts.hpp"

namespace gbe::editor {

struct Point {
    int x = 0;
    int y = 0;
    bool operator==(const Point&) const = default;
};

// --- Reading objects -----------------------------------------------------------
const model::Component* findComponent(const model::GameObject& object, std::string_view type);
const model::GameObject* findObject(const model::Scene& scene, std::string_view id);
// The Transform position (relative to the parent), if the object has a Transform.
std::optional<Point> localPosition(const model::GameObject& object);
// Screen position: own position plus all parents' positions (what the GBA shows).
Point worldPosition(const model::Scene& scene, const model::GameObject& object);
// The asset ID a SpriteRenderer shows, or "" when there is none.
std::string spriteOf(const model::GameObject& object);
// SpriteRenderer "frame" (0 if missing or not a SpriteRenderer).
int frameOf(const model::GameObject& object);

// --- What the scene uses of the GBA's sprite hardware -----------------------------
// Computed with the same planning the code generator uses, so the numbers are
// what the built game will use.
struct ResourceUsage {
    int sprites = 0;  // OAM entries (limit 128)
    int tiles = 0;    // 8x8 sprite tiles in VRAM (limit 1024 in 4bpp mode)
    int banks = 0;    // 16-color sprite palettes (limit 16)
    static constexpr int kMaxSprites = 128, kMaxTiles = 1024, kMaxBanks = 16;
};

class Document {
public:
    // Loads the project in `root` (the folder with the .gbeproj file).
    static std::optional<Document> open(const std::filesystem::path& root, Diagnostics& diags);

    const model::Project& project() const { return project_; }
    const model::Scene& scene() const { return project_.scenes[sceneIndex_]; }
    const std::filesystem::path& root() const { return project_.root; }

    // --- Edits (each one is an undo step; they return false if nothing changed) ---
    // New object with a Transform at (x, y). Returns its ID.
    std::string createObject(const std::string& name, int x, int y);
    // A name like "GameObject 3" that no object in the scene has yet.
    std::string uniqueObjectName(const std::string& base) const;
    // Deletes the object and its children (children of children too).
    bool deleteObject(const std::string& objectId);
    bool renameObject(const std::string& objectId, const std::string& name, Diagnostics& diags);
    // Moves the object so that its SCREEN position becomes (x, y); the stored
    // position stays relative to the parent.
    bool moveObject(const std::string& objectId, Point screen, int session);
    // type "Transform", "SpriteRenderer", "BoxCollider", or "SpriteAnimator".
    // SpriteRenderer needs `spriteAsset` and a Transform. BoxCollider needs a
    // Transform (size defaults to 16×16). SpriteAnimator needs a SpriteRenderer.
    bool addComponent(const std::string& objectId, const std::string& type, const std::string& spriteAsset,
                      Diagnostics& diags);
    bool removeComponent(const std::string& objectId, const std::string& componentId, Diagnostics& diags);
    // Sets one field of a component, e.g. "priority" = 2 or "sprite" = "ast_...".
    // For SpriteRenderer "frame", out-of-range values are rejected (no clamp) with a
    // message on `diags`. Changing "sprite" clamps "frame" down if it no longer fits.
    bool setComponentField(const std::string& objectId, const std::string& componentId, const std::string& key,
                           const nlohmann::json& value, int session, Diagnostics& diags);
    // Scene background tilemap (M3.1): asset ID of an imported PNG, or "" to clear.
    bool setBackgroundTilemap(const std::string& assetId, Diagnostics& diags);

    // --- Scripts (D-017). Scripts are read from scripts/ each time they are asked for. ---
    std::vector<scripts::ScriptInfo> availableScripts(Diagnostics& diags) const;
    // Creates scripts/<name>.hpp and .cpp from the starter templates. Never overwrites
    // (the files belong to the user). Like an import, it is not an undo step.
    bool createScript(const std::string& name, Diagnostics& diags);
    // Adds a Script component that runs `script` (a name from availableScripts()) to the object.
    // Its values start at the script's defaults.
    bool addScript(const std::string& objectId, const std::string& script, Diagnostics& diags);
    // Sets one GBE_PROPERTY value of a Script component. `text` is what the user typed
    // ("2.25", "3", "true"). Invalid text, or a value the type cannot hold exactly, is
    // rejected with a message and nothing changes.
    bool setScriptValue(const std::string& objectId, const std::string& componentId, const std::string& property,
                        const std::string& text, int session, Diagnostics& diags);

    // --- Undo / redo ---
    bool canUndo() const { return !undo_.empty(); }
    bool canRedo() const { return !redo_.empty(); }
    bool undo();
    bool redo();
    std::string undoText() const;  // e.g. "Move Player"; "" when there is nothing to undo
    std::string redoText() const;
    int newSession() { return ++lastSession_; }

    // Increases on every change of the scene (edit, undo, redo, import), so a
    // window can tell cheaply whether it needs to redraw.
    int revision() const { return revision_; }

    // --- Files ---
    // True when the scene differs from its file on disk.
    bool isModified() const;
    // Writes the scene file (canonical JSON). The images and .meta files are
    // written when they are imported.
    bool save(Diagnostics& diags);
    // Copies the PNG into assets/ and writes its .meta (see codegen::importSprite).
    // This is written to disk at once and is not an undo step.
    std::optional<model::AssetMeta> importSprite(const std::filesystem::path& image, Diagnostics& diags);
    // Grid-unpacks an imported sheet into individual sprites (not undoable).
    std::optional<std::vector<model::AssetMeta>> unpackSprite(const std::string& assetId, int cellWidth,
                                                              int cellHeight, Diagnostics& diags);
    // Asset file ops (disk + in-memory list). Not undoable. Scenes keep working
    // across rename/move because they store the asset ID.
    bool deleteAsset(const std::string& assetId, Diagnostics& diags);
    std::optional<model::AssetMeta> renameAsset(const std::string& assetId, const std::string& newStem,
                                                Diagnostics& diags);
    std::optional<model::AssetMeta> moveAsset(const std::string& assetId, const std::string& folder,
                                              Diagnostics& diags);
    bool createAssetFolder(const std::string& folder, Diagnostics& diags);
    bool deleteAssetFolder(const std::string& folder, Diagnostics& diags);
    // Asset display name: the image's file name without extension ("robot").
    static std::string assetName(const model::AssetMeta& asset);

    // The sprite as the GBA will show it (colors already reduced to 15 bits),
    // or nullptr if the image cannot be converted. Cached.
    const assets::ConvertedSprite* sprite(const std::string& assetId) const;
    // Mode 0 BG tilemap conversion of an imported PNG, or nullptr if it cannot
    // be used as a tilemap (wrong size / too many colors / too many unique tiles).
    const assets::ConvertedTilemap* tilemap(const std::string& assetId) const;

    // --- Build ---
    std::optional<ResourceUsage> resources(Diagnostics& diags) const;
    // The gen_* file texts for the current (possibly unsaved) state, without
    // writing disk. Used by the Generated code panel. Sorted by file name.
    std::optional<std::vector<codegen::GeneratedFile>> previewGenerated(Diagnostics& diags) const;
    // Writes generated/ from the current (possibly unsaved) state.
    std::optional<codegen::GenerateResult> generate(Diagnostics& diags) const;
    // The ROM that `make` produces (named after the Makefile's TARGET, which
    // `gbe new` sets from the project name), or the only .gba file in the folder.
    std::optional<std::filesystem::path> romPath() const;

private:
    struct Step {
        std::string text;      // "Move Player"
        std::string mergeTag;  // what kind of edit on what, e.g. "move obj_..."
        int session = 0;
        model::Scene before;
        model::Scene after;
    };

    template <typename Change>
    bool edit(const std::string& text, const std::string& mergeTag, int session, Change&& change);
    model::Scene& mutableScene() { return project_.scenes[sceneIndex_]; }

    model::Project project_;
    size_t sceneIndex_ = 0;
    std::vector<Step> undo_;
    std::vector<Step> redo_;
    int lastSession_ = 0;
    int revision_ = 0;
    std::string savedText_;  // the scene file as last loaded or saved
    mutable std::map<std::string, std::optional<assets::ConvertedSprite>> spriteCache_;
    mutable std::map<std::string, std::optional<assets::ConvertedTilemap>> tilemapCache_;
};

}  // namespace gbe::editor

