#pragma once
// =============================================================================
// Project operations used by the CLI (and later the editor):
// creating a project, importing an image, adding a sprite object.
//
// Each one checks everything first and only then writes files, so a failed
// operation leaves the project unchanged.
// =============================================================================

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "gbe/common/diagnostics.hpp"
#include "gbe/model/project.hpp"

namespace gbe::codegen {

// Creates a new project in `folder` (which must not exist or be empty):
//   <Name>.gbeproj, scenes/Main.scene, assets/, scripts/, Makefile, main.cpp,
//   .gitignore, then generates generated/ so `make` works right away.
// `engineRuntime` is the engine's runtime/ folder; the Makefile points to it.
bool createProject(const std::filesystem::path& folder, const std::string& name,
                   const std::filesystem::path& engineRuntime, Diagnostics& diags);

// Imports a PNG into assets/ with a .meta sidecar. Legal GBA sizes are checked
// as sprites (≤15 colors + transparency). Larger images are kept as sheets for
// Unpack / frame grid — they are not placed in the ROM until framed or split.
std::optional<model::AssetMeta> importSprite(const std::filesystem::path& projectRoot,
                                             const std::filesystem::path& image, Diagnostics& diags);

// Grid-unpacks an imported sprite sheet into one PNG+.meta per non-empty cell.
// `sprite` is an asset ID, file stem, or project-relative path. The original
// sheet is left unchanged. Cell size must be a legal GBA sprite size. New files
// are written next to the sheet (same folder under assets/).
std::optional<std::vector<model::AssetMeta>> unpackSpriteSheet(const std::filesystem::path& projectRoot,
                                                               const std::string& sprite, int cellWidth,
                                                               int cellHeight, Diagnostics& diags);

// Deletes an imported sprite (PNG + .meta). Refuses if any SpriteRenderer still
// points at it. `sprite` is an ID, stem, or project-relative path.
bool deleteAsset(const std::filesystem::path& projectRoot, const std::string& sprite, Diagnostics& diags);

// Renames the image file stem (keeps folder and asset ID). Scenes keep working
// because they store the ID, not the path.
std::optional<model::AssetMeta> renameAsset(const std::filesystem::path& projectRoot, const std::string& sprite,
                                            const std::string& newStem, Diagnostics& diags);

// Moves a sprite into `folder` under assets/ ("" = assets root). Creates the
// folder if needed. Asset ID is unchanged.
std::optional<model::AssetMeta> moveAsset(const std::filesystem::path& projectRoot, const std::string& sprite,
                                          const std::string& folder, Diagnostics& diags);

// Creates assets/<folder>/ (nested paths allowed: "enemies/boss"). No-op success
// if it already exists as a directory.
bool createAssetFolder(const std::filesystem::path& projectRoot, const std::string& folder, Diagnostics& diags);

// Removes an empty folder under assets/. Fails if it still holds files or
// subfolders.
bool deleteAssetFolder(const std::filesystem::path& projectRoot, const std::string& folder, Diagnostics& diags);

// Project-relative folder paths under assets/ (including empty ones), sorted.
// Example: "assets/enemies". The assets root itself is not listed.
std::vector<std::string> listAssetFolders(const std::filesystem::path& projectRoot);

struct NewSpriteObject {
    std::string name;
    std::string sprite;  // asset ID, file name without extension, or project-relative path
    int x = 0;
    int y = 0;
    int priority = 1;
    std::string scene;  // scene name; empty = the start scene
};

// Adds a game object with a Transform and a SpriteRenderer to a scene file.
bool addSpriteObject(const std::filesystem::path& projectRoot, const NewSpriteObject& request, Diagnostics& diags);

// Creates scripts/<name>.hpp and .cpp from the starter templates (a D-pad
// movement script with a `speed` property). Refuses if either file exists:
// files in scripts/ belong to the user and are never overwritten.
bool createScript(const std::filesystem::path& projectRoot, const std::string& name, Diagnostics& diags);

// Adds a Script component for `script` to the object named `objectName` in the
// start scene (or `scene`). The script must exist in scripts/.
bool addScriptComponent(const std::filesystem::path& projectRoot, const std::string& objectName,
                        const std::string& script, const std::string& scene, Diagnostics& diags);

// The Makefile's GBE_RUNTIME value for a project in `projectFolder`: a relative
// path when possible, in the form devkitPro's make understands ("/c/..." for
// another drive). Spaces are not supported by make and produce a warning.
std::string makeRuntimePath(const std::filesystem::path& projectFolder, const std::filesystem::path& engineRuntime,
                            Diagnostics& diags);

// M2.5: self-contained source export. Generates the project, then copies
// main.cpp, Makefile (GBE_RUNTIME := runtime), scripts/, generated/, and a full
// runtime/ tree into `outDir`, plus README.md and THIRD_PARTY_LICENSES.txt.
// `outDir` must not exist, or must be an empty directory. Does not copy
// .gbeproj, scenes/, or assets/ (tile data is already in generated/).
bool exportSource(const std::filesystem::path& projectRoot, const std::filesystem::path& outDir,
                  const std::filesystem::path& engineRuntime, Diagnostics& diags);

}  // namespace gbe::codegen
