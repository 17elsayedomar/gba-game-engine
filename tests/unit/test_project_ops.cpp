#include <algorithm>

#include "doctest.h"
#include "gbe/build/make_runner.hpp"
#include "gbe/codegen/generate.hpp"
#include "gbe/codegen/project_ops.hpp"
#include "test_helpers.hpp"

using namespace gbe;

TEST_CASE("M1.2 acceptance 1: gbe new creates the documented folder layout") {
    test::TempDir dir;
    const fs::path project = dir.path() / "MyGame";
    Diagnostics diags;
    REQUIRE_MESSAGE(codegen::createProject(project, "", test::engineRuntime(), diags), diags.format());

    for (const char* path : {"MyGame.gbeproj", "scenes/Main.scene", "Makefile", "main.cpp", ".gitignore",
                             "scripts/README.md", "generated/gen_game.cpp", "generated/gen_build.mk",
                             "generated/gen_scene_main.cpp"}) {
        CHECK_MESSAGE(fs::is_regular_file(project / path), path);
    }
    CHECK(fs::is_directory(project / "assets"));

    auto loaded = model::loadProject(project, diags);
    REQUIRE(loaded);
    CHECK(loaded->settings.name == "MyGame");
    CHECK(loaded->settings.romTitle == "MYGAME");
    CHECK(test::read(project / "generated" / "gen_build.mk").find("GBE_RUNTIME_MODULES := core\n") !=
          std::string::npos);

    // The Makefile points at the engine runtime with a relative path.
    std::string makefile = test::read(project / "Makefile");
    CHECK(makefile.find("GBE_RUNTIME ?= ") != std::string::npos);
    CHECK(makefile.find("TARGET      := mygame") != std::string::npos);

    Diagnostics again;
    CHECK_FALSE(codegen::createProject(project, "", test::engineRuntime(), again));
    CHECK(again.format().find("not an empty folder") != std::string::npos);
}

TEST_CASE("M1.2 acceptance 2: importing a PNG creates an asset and a .meta sidecar") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));

    auto meta = codegen::importSprite(project, test::sampleDir() / "assets" / "robot.png", diags);
    REQUIRE_MESSAGE(meta, diags.format());
    CHECK(meta->path == "assets/robot.png");
    CHECK(test::read(project / "assets" / "robot.png") == test::read(test::sampleDir() / "assets" / "robot.png"));
    CHECK(fs::is_regular_file(project / "assets" / "robot.png.meta"));

    Diagnostics twice;
    CHECK_FALSE(codegen::importSprite(project, test::sampleDir() / "assets" / "robot.png", twice));
    CHECK(twice.format().find("already imported") != std::string::npos);

    // Adding an object makes it part of the generated scene.
    codegen::NewSpriteObject request;
    request.name = "Player";
    request.sprite = "robot";
    request.x = 100;
    request.y = 60;
    REQUIRE_MESSAGE(codegen::addSpriteObject(project, request, diags), diags.format());
    REQUIRE(codegen::generateProject(project, diags));
    std::string scene = test::read(project / "generated" / "gen_scene_main.cpp");
    CHECK(scene.find(".x = 100,") != std::string::npos);
    CHECK(scene.find("// --- GameObject \"Player\" (scene \"Main\")") != std::string::npos);
}

TEST_CASE("a failed import leaves the project unchanged") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));
    auto before = test::readTree(project);

    std::vector<std::uint8_t> rgba(8 * 8 * 4, 255);
    for (int i = 0; i < 64; ++i) rgba[i * 4] = static_cast<std::uint8_t>(i * 4);  // 64 reds -> 32 GBA colors
    test::writePng(dir.path() / "busy.png", 8, 8, rgba);
    Diagnostics failed;
    CHECK_FALSE(codegen::importSprite(project, dir.path() / "busy.png", failed));
    CHECK(failed.format().find("busy.png") != std::string::npos);
    CHECK(failed.format().find("uses 32 colors") != std::string::npos);
    CHECK(test::readTree(project) == before);
}

TEST_CASE("M2.2: unpackSpriteSheet writes one PNG+.meta per non-empty cell") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));

    // 16x8 sheet: left red, right empty (transparent) → only cell 0 is written.
    std::vector<std::uint8_t> rgba(16 * 8 * 4, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 8; ++x) {
            std::uint8_t* p = &rgba[(y * 16 + x) * 4];
            p[0] = 248;
            p[3] = 255;
        }
    }
    test::writePng(dir.path() / "sheet.png", 16, 8, rgba);
    auto sheet = codegen::importSprite(project, dir.path() / "sheet.png", diags);
    REQUIRE_MESSAGE(sheet, diags.format());

    auto created = codegen::unpackSpriteSheet(project, sheet->id, 8, 8, diags);
    REQUIRE_MESSAGE(created, diags.format());
    REQUIRE(created->size() == 1);
    CHECK(created->at(0).path == "assets/sheet_0.png");
    CHECK(fs::is_regular_file(project / "assets" / "sheet_0.png"));
    CHECK(fs::is_regular_file(project / "assets" / "sheet_0.png.meta"));
    CHECK(fs::is_regular_file(project / "assets" / "sheet.png"));  // original kept
    CHECK_FALSE(fs::exists(project / "assets" / "sheet_1.png"));

    Diagnostics again;
    CHECK_FALSE(codegen::unpackSpriteSheet(project, sheet->id, 8, 8, again));
    CHECK(again.format().find("already exists") != std::string::npos);
}

TEST_CASE("oversized sheet imports for unpack without being a GBA size") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));

    // 24x8 is not a GBA OBJ size; magenta fill + one red pixel in the left cell.
    std::vector<std::uint8_t> rgba(24 * 8 * 4, 0);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = 255;
        rgba[i + 2] = 255;
        rgba[i + 3] = 255;
    }
    rgba[(3 * 24 + 3) * 4 + 0] = 248;
    rgba[(3 * 24 + 3) * 4 + 1] = 0;
    rgba[(3 * 24 + 3) * 4 + 2] = 0;
    rgba[(3 * 24 + 3) * 4 + 3] = 255;

    test::writePng(dir.path() / "wide.png", 24, 8, rgba);
    auto sheet = codegen::importSprite(project, dir.path() / "wide.png", diags);
    REQUIRE_MESSAGE(sheet, diags.format());
    CHECK(diags.format().find("imported as a sheet") != std::string::npos);

    auto created = codegen::unpackSpriteSheet(project, sheet->id, 8, 8, diags);
    REQUIRE_MESSAGE(created, diags.format());
    REQUIRE(created->size() == 1);
    CHECK(created->at(0).path == "assets/wide_0.png");
}

TEST_CASE("asset delete / rename / move / folders") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));
    auto meta = codegen::importSprite(project, test::sampleDir() / "assets" / "robot.png", diags);
    REQUIRE(meta);

    REQUIRE_MESSAGE(codegen::createAssetFolder(project, "enemies", diags), diags.format());
    CHECK(fs::is_directory(project / "assets" / "enemies"));
    auto folders = codegen::listAssetFolders(project);
    REQUIRE(std::find(folders.begin(), folders.end(), "assets/enemies") != folders.end());

    auto moved = codegen::moveAsset(project, meta->id, "enemies", diags);
    REQUIRE_MESSAGE(moved, diags.format());
    CHECK(moved->path == "assets/enemies/robot.png");
    CHECK(moved->id == meta->id);
    CHECK(fs::is_regular_file(project / "assets" / "enemies" / "robot.png"));
    CHECK(fs::is_regular_file(project / "assets" / "enemies" / "robot.png.meta"));
    CHECK_FALSE(fs::exists(project / "assets" / "robot.png"));

    auto renamed = codegen::renameAsset(project, moved->id, "hero", diags);
    REQUIRE_MESSAGE(renamed, diags.format());
    CHECK(renamed->path == "assets/enemies/hero.png");
    CHECK(renamed->id == meta->id);

    // Still referenced → refuse delete.
    codegen::NewSpriteObject request;
    request.name = "Player";
    request.sprite = renamed->id;
    request.x = 10;
    request.y = 10;
    REQUIRE(codegen::addSpriteObject(project, request, diags));
    Diagnostics used;
    CHECK_FALSE(codegen::deleteAsset(project, renamed->id, used));
    CHECK(used.format().find("still used") != std::string::npos);

    // Unused second sprite can be deleted; then the empty folder.
    auto spare = codegen::importSprite(project, test::sampleDir() / "assets" / "robot.png", diags);
    // Same filename already under enemies/ as hero — import copies as assets/robot.png again.
    REQUIRE_MESSAGE(spare, diags.format());
    REQUIRE_MESSAGE(codegen::deleteAsset(project, spare->id, diags), diags.format());
    CHECK_FALSE(fs::exists(project / spare->path));

    Diagnostics notEmpty;
    CHECK_FALSE(codegen::deleteAssetFolder(project, "enemies", notEmpty));
    CHECK(notEmpty.format().find("not empty") != std::string::npos);
}

TEST_CASE("runtime path and MSYS paths for make") {
    Diagnostics diags;
    CHECK(codegen::makeRuntimePath(test::sampleDir(), test::engineRuntime(), diags) == "../../runtime");
    CHECK(build::toMsysPath("C:\\Users\\me\\Game") == "/c/Users/me/Game");
}

TEST_CASE("M2.1 CLI ops: new-script creates starter files and refuses to overwrite") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));

    REQUIRE_MESSAGE(codegen::createScript(project, "PlayerController", diags), diags.format());
    CHECK(fs::is_regular_file(project / "scripts" / "player_controller.hpp"));
    CHECK(fs::is_regular_file(project / "scripts" / "player_controller.cpp"));
    std::string header = test::read(project / "scripts" / "player_controller.hpp");
    CHECK(header.find("struct PlayerController") != std::string::npos);
    CHECK(header.find("GBE_PROPERTY(gbe::fixed, speed, \"1.5\"") != std::string::npos);

    Diagnostics again;
    CHECK_FALSE(codegen::createScript(project, "PlayerController", again));
    CHECK(again.format().find("already exists") != std::string::npos);
}

TEST_CASE("M2.5 export: self-contained tree with local runtime and scripts") {
    test::TempDir dir;
    const fs::path project = dir.path() / "move_sprite";
    test::copyProject(test::moveSampleDir(), project);
    const fs::path out = dir.path() / "move_export";
    Diagnostics diags;
    REQUIRE_MESSAGE(codegen::exportSource(project, out, test::engineRuntime(), diags), diags.format());

    for (const char* path : {"main.cpp", "Makefile", "README.md", "THIRD_PARTY_LICENSES.txt",
                             "scripts/player_controller.hpp", "scripts/player_controller.cpp",
                             "generated/gen_scene_main.cpp", "generated/gen_build.mk",
                             "runtime/include/gbe/core.hpp", "runtime/include/gbe/collision.hpp",
                             "runtime/src/core/core.cpp", "runtime/src/sprites/sprites.cpp"}) {
        CHECK_MESSAGE(fs::is_regular_file(out / path), path);
    }
    CHECK_FALSE(fs::exists(out / "move_sprite.gbeproj"));
    CHECK_FALSE(fs::exists(out / "scenes"));
    CHECK_FALSE(fs::exists(out / "assets"));

    const std::string makefile = test::read(out / "Makefile");
    CHECK(makefile.find("GBE_RUNTIME ?= runtime") != std::string::npos);
    CHECK(makefile.find("../../runtime") == std::string::npos);

    const std::string script = test::read(out / "scripts" / "player_controller.cpp");
    CHECK(script == test::read(test::moveSampleDir() / "scripts" / "player_controller.cpp"));

    Diagnostics again;
    CHECK_FALSE(codegen::exportSource(project, out, test::engineRuntime(), again));
    CHECK(again.format().find("not an empty folder") != std::string::npos);

    // Two fresh exports of the same project are byte-identical for key files.
    const fs::path out2 = dir.path() / "move_export_b";
    REQUIRE(codegen::exportSource(project, out2, test::engineRuntime(), diags));
    CHECK(test::read(out / "generated" / "gen_scene_main.cpp") ==
          test::read(out2 / "generated" / "gen_scene_main.cpp"));
    CHECK(test::read(out / "Makefile") == test::read(out2 / "Makefile"));
}

TEST_CASE("M2.1 CLI ops: add-script attaches a Script component and generates") {
    test::TempDir dir;
    const fs::path project = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE(codegen::createProject(project, "Game", test::engineRuntime(), diags));
    REQUIRE(codegen::importSprite(project, test::sampleDir() / "assets" / "robot.png", diags));
    codegen::NewSpriteObject request;
    request.name = "Player";
    request.sprite = "robot";
    request.x = 100;
    request.y = 60;
    REQUIRE(codegen::addSpriteObject(project, request, diags));
    REQUIRE(codegen::createScript(project, "PlayerController", diags));
    REQUIRE_MESSAGE(codegen::addScriptComponent(project, "Player", "PlayerController", "", diags), diags.format());
    REQUIRE(codegen::generateProject(project, diags));

    std::string scene = test::read(project / "generated" / "gen_scene_main.cpp");
    CHECK(scene.find("PlayerController") != std::string::npos);
    CHECK(scene.find("gbe::fixed::from_raw(384)") != std::string::npos);

    Diagnostics twice;
    CHECK_FALSE(codegen::addScriptComponent(project, "Player", "PlayerController", "", twice));
    CHECK(twice.format().find("already has the script") != std::string::npos);
}
