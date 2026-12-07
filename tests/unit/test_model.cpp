#include "doctest.h"
#include "gbe/model/project.hpp"
#include "test_helpers.hpp"

using namespace gbe;

namespace {

// A valid scene with one placeholder to break on purpose.
std::string sceneText(const std::string& extra = "") {
    return "{\n"
           "  \"backgroundColor\": \"#000000\",\n"
           "  \"format\": \"gbe.scene\",\n"
           "  \"formatVersion\": 1,\n"
           "  \"id\": \"scn_0000000000000001\",\n"
           "  \"name\": \"Main\",\n"
           "  \"objects\": [],\n" +
           extra +
           "  \"profile\": \"tiled2d\",\n"
           "  \"videoMode\": 0\n"
           "}\n";
}

}  // namespace

TEST_CASE("M1.2 acceptance 3: load -> save of a scene is byte-identical") {
    std::string original = test::read(test::sampleDir() / "scenes" / "Main.scene");
    Diagnostics diags;
    auto scene = model::parseScene(original, "scenes/Main.scene", diags);
    REQUIRE_MESSAGE(scene, diags.format());
    CHECK(model::serializeScene(*scene) == original);

    // The project and asset files round-trip too.
    std::string projectText = test::read(test::sampleDir() / "hello_sprite.gbeproj");
    auto settings = model::parseProjectSettings(projectText, "hello_sprite.gbeproj", diags);
    REQUIRE(settings);
    CHECK(model::serializeProjectSettings(*settings) == projectText);
    std::string metaText = test::read(test::sampleDir() / "assets" / "robot.png.meta");
    auto meta = model::parseAssetMeta(metaText, "assets/robot.png.meta", diags);
    REQUIRE(meta);
    CHECK(meta->frameWidth == 0);
    CHECK(meta->frameHeight == 0);
    CHECK(model::serializeAssetMeta(*meta) == metaText);
}

TEST_CASE("M2.2: sprite .meta may store a frame grid") {
    const std::string sheetMeta =
        "{\n"
        "  \"bpp\": 4,\n"
        "  \"format\": \"gbe.asset\",\n"
        "  \"formatVersion\": 1,\n"
        "  \"frameHeight\": 16,\n"
        "  \"frameWidth\": 16,\n"
        "  \"id\": \"ast_00000000000000aa\",\n"
        "  \"type\": \"sprite\"\n"
        "}\n";
    Diagnostics diags;
    auto meta = model::parseAssetMeta(sheetMeta, "assets/walk.png.meta", diags);
    REQUIRE_MESSAGE(meta, diags.format());
    CHECK(meta->frameWidth == 16);
    CHECK(meta->frameHeight == 16);
    CHECK(meta->hasFrameGrid());
    CHECK(model::serializeAssetMeta(*meta) == sheetMeta);

    Diagnostics half;
    CHECK_FALSE(model::parseAssetMeta(
        "{\n  \"bpp\": 4,\n  \"format\": \"gbe.asset\",\n  \"formatVersion\": 1,\n"
        "  \"frameWidth\": 16,\n  \"id\": \"ast_00000000000000ab\",\n  \"type\": \"sprite\"\n}\n",
        "assets/bad.png.meta", half));
    CHECK(half.format().find("both \"frameWidth\" and \"frameHeight\"") != std::string::npos);
}

TEST_CASE("scene loading is strict and names the problem") {
    Diagnostics diags;
    CHECK(model::parseScene(sceneText(), "s.scene", diags));
    CHECK_FALSE(diags.hasErrors());

    Diagnostics typo;
    CHECK_FALSE(model::parseScene(sceneText("  \"postion\": 1,\n"), "s.scene", typo));
    CHECK(typo.format().find("unknown key \"postion\"") != std::string::npos);

    Diagnostics decimal;
    CHECK_FALSE(model::parseScene(sceneText("  \"speed\": 1.5,\n"), "s.scene", decimal));
    CHECK(decimal.format().find("decimal number 1.5") != std::string::npos);

    Diagnostics broken;
    CHECK_FALSE(model::parseScene("{ \"format\": ", "s.scene", broken));
    CHECK(broken.format().find("error: s.scene: not valid JSON") == 0);

    Diagnostics newer;
    std::string future = sceneText();
    future.replace(future.find("\"formatVersion\": 1"), 18, "\"formatVersion\": 9");
    CHECK_FALSE(model::parseScene(future, "s.scene", newer));
    CHECK(newer.format().find("newer engine version") != std::string::npos);
}

TEST_CASE("the sample project loads") {
    Diagnostics diags;
    auto project = model::loadProject(test::sampleDir(), diags);
    REQUIRE_MESSAGE(project, diags.format());
    CHECK(project->settings.romTitle == "HELLOSPRITE");
    REQUIRE(project->scenes.size() == 1);
    CHECK(project->scenes[0].path == "scenes/Main.scene");
    REQUIRE(project->assets.size() == 1);
    CHECK(project->assets[0].path == "assets/robot.png");
    CHECK(project->findScene(project->settings.startScene) != nullptr);
}

TEST_CASE("duplicate IDs and a missing start scene are errors") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    std::string scene = test::read(dir.path() / "scenes" / "Main.scene");
    test::write(dir.path() / "scenes" / "Copy.scene", scene);
    Diagnostics diags;
    CHECK_FALSE(model::loadProject(dir.path(), diags));
    CHECK(diags.format().find("is used more than once") != std::string::npos);

    fs::remove(dir.path() / "scenes" / "Copy.scene");
    fs::remove(dir.path() / "scenes" / "Main.scene");
    Diagnostics noScene;
    CHECK_FALSE(model::loadProject(dir.path(), noScene));
    CHECK(noScene.format().find("\"startScene\"") != std::string::npos);
}

TEST_CASE("ROM titles") {
    CHECK(model::defaultRomTitle("My Game!") == "MY_GAME");
    CHECK(model::defaultRomTitle("a very long project name") == "A_VERY_LONG");
    CHECK(model::isValidRomTitle("HELLOSPRITE"));
    CHECK_FALSE(model::isValidRomTitle("hello"));
    CHECK_FALSE(model::isValidRomTitle("THIRTEEN_CHAR"));
}
