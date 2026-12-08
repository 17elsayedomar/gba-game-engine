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

// Imports a PNG as a sprite: checks that it converts, copies it into assets/
// (unless it is already there) and writes its .meta sidecar with a new ID.
std::optional<model::AssetMeta> importSprite(const std::filesystem::path& projectRoot,
                                             const std::filesystem::path& image, Diagnostics& diags);

// Grid-unpacks an imported sprite sheet into one PNG+.meta per non-empty cell.
// `sprite` is an asset ID, file stem, or project-relative path. The original
// sheet is left unchanged. Cell size must be a legal GBA sprite size.
std::optional<std::vector<model::AssetMeta>> unpackSpriteSheet(const std::filesystem::path& projectRoot,
                                                               const std::string& sprite, int cellWidth,
                                                               int cellHeight, Diagnostics& diags);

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

}  // namespace gbe::codegen
