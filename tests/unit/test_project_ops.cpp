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
