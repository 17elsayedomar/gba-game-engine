#include "doctest.h"
#include "gbe/codegen/generate.hpp"
#include "gbe/codegen/template.hpp"
#include "test_helpers.hpp"

using namespace gbe;

namespace {

std::map<std::string, std::string> generateCopy(const fs::path& folder, const fs::path& sample = test::sampleDir()) {
    test::copyProject(sample, folder);
    fs::remove_all(folder / "generated");
    Diagnostics diags;
    auto result = codegen::generateProject(folder, diags);
    REQUIRE_MESSAGE(result, diags.format());
    return test::readTree(folder / "generated");
}

// Replaces the first occurrence of `from` in a project file.
void edit(const fs::path& file, const std::string& from, const std::string& to) {
    std::string text = test::read(file);
    size_t at = text.find(from);
    REQUIRE_MESSAGE(at != std::string::npos, from);
    text.replace(at, from.size(), to);
    test::write(file, text);
}

std::string generateErrors(const fs::path& folder) {
    Diagnostics diags;
    CHECK_FALSE(codegen::generateProject(folder, diags));
    return diags.format();
}

}  // namespace

TEST_CASE("M1.2 acceptance 5: golden files - the sample's generated/ folder is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path());
    auto golden = test::readTree(test::sampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
}

TEST_CASE("M2.1 acceptance 4: golden files - move_sprite generated/ is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path(), test::moveSampleDir());
    auto golden = test::readTree(test::moveSampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
    // The sample names the script and its default speed in comments / values.
    const std::string& scene = generated.at("gen_scene_main.cpp");
    CHECK(scene.find("PlayerController") != std::string::npos);
    CHECK(scene.find("gbe::fixed::from_raw(384)") != std::string::npos);  // 1.5 × 256
}

TEST_CASE("M2.2 acceptance 5: golden files - anim_sprite generated/ is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path(), test::animSampleDir());
    auto golden = test::readTree(test::animSampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
    const std::string& scene = generated.at("gen_scene_main.cpp");
    CHECK(scene.find(".frame_count = 2,") != std::string::npos);
    CHECK(scene.find(".tiles_per_frame = 4,") != std::string::npos);
    CHECK(scene.find("gbe::animation::advance_all") != std::string::npos);
    CHECK(scene.find(".anim_hold = 2,") != std::string::npos);
}

TEST_CASE("M2.3: golden files - scroll_camera generated/ is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path(), test::scrollSampleDir());
    auto golden = test::readTree(test::scrollSampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
    const std::string& scene = generated.at("gen_scene_main.cpp");
    CHECK(scene.find("gbe::camera::x") != std::string::npos);
    CHECK(scene.find("CameraFollow") != std::string::npos);
    CHECK(scene.find("gbe::camera::reset()") != std::string::npos);
}

TEST_CASE("M2.4: golden files - bump_walls generated/ is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path(), test::bumpSampleDir());
    auto golden = test::readTree(test::bumpSampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
    const std::string& scene = generated.at("gen_scene_main.cpp");
    CHECK(scene.find("gbe::collision::resolve_solids") != std::string::npos);
    CHECK(scene.find(".col_w = 16,") != std::string::npos);
    CHECK(scene.find(".col_static = true,") != std::string::npos);
    CHECK(scene.find("PlayerController") != std::string::npos);
}

TEST_CASE("M3.1: golden files - tile_bg generated/ is reproduced exactly") {
    test::TempDir dir;
    auto generated = generateCopy(dir.path(), test::tileSampleDir());
    auto golden = test::readTree(test::tileSampleDir() / "generated");
    REQUIRE(generated.size() == golden.size());
    for (const auto& [name, content] : golden) {
        INFO("generated/", name, " differs from the checked-in golden file");
        REQUIRE(generated.count(name));
        CHECK(generated.at(name) == content);
    }
    const std::string& scene = generated.at("gen_scene_main.cpp");
    CHECK(scene.find("gbe/bg.hpp") != std::string::npos);
    CHECK(scene.find("gbe::bg::setup_bg0()") != std::string::npos);
    CHECK(scene.find(".bg0 = true") != std::string::npos);
    CHECK(scene.find("bg_checker") != std::string::npos);
    const std::string& mk = generated.at("gen_build.mk");
    CHECK(mk.find("bg") != std::string::npos);
}

TEST_CASE("M1.2 acceptance 4: generating twice, in two different folders, gives identical files") {
    test::TempDir a, b;
    fs::path deeper = b.path() / "some other" / "place";
    auto first = generateCopy(a.path());
    auto second = generateCopy(deeper);
    CHECK(first == second);

    // Generating again in place changes nothing and rewrites nothing.
    Diagnostics diags;
    auto again = codegen::generateProject(a.path(), diags);
    REQUIRE(again);
    CHECK(again->written == 0);
    CHECK(again->unchanged == static_cast<int>(first.size()));
    CHECK(test::readTree(a.path() / "generated") == first);
}

TEST_CASE("M1.2 acceptance 10: files outside generated/ are never touched") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    const std::string script = "// my code\nint answer() { return 42; }\n";
    test::write(dir.path() / "scripts" / "player.cpp", script);
    test::write(dir.path() / "generated" / "notes.txt", "mine\n");
    std::string makefile = test::read(dir.path() / "Makefile");
    std::string mainCpp = test::read(dir.path() / "main.cpp");

    Diagnostics diags;
    REQUIRE(codegen::generateProject(dir.path(), diags));
    CHECK(test::read(dir.path() / "scripts" / "player.cpp") == script);
    CHECK(test::read(dir.path() / "generated" / "notes.txt") == "mine\n");
    CHECK(test::read(dir.path() / "Makefile") == makefile);
    CHECK(test::read(dir.path() / "main.cpp") == mainCpp);
    CHECK(diags.format().find("generated/notes.txt: is not a generated (gen_) file") != std::string::npos);
}

TEST_CASE("outdated gen_ files are removed") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    test::write(dir.path() / "generated" / "gen_scene_old.cpp", "old\n");
    Diagnostics diags;
    auto result = codegen::generateProject(dir.path(), diags);
    REQUIRE(result);
    CHECK(result->removed == 1);
    CHECK_FALSE(fs::exists(dir.path() / "generated" / "gen_scene_old.cpp"));
}

TEST_CASE("scene mistakes are reported with the file and the object") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    const fs::path scene = dir.path() / "scenes" / "Main.scene";
    const std::string original = test::read(scene);

    edit(scene, "\"priority\": 1", "\"priority\": 7");
    CHECK(generateErrors(dir.path()).find("scenes/Main.scene: \"priority\" of SpriteRenderer of object \"Player\" must be 0-3") !=
          std::string::npos);

    test::write(scene, original);
    edit(scene, "ast_9e8d7c6b5a493827", "ast_0000000000000000");
    CHECK(generateErrors(dir.path()).find("not an imported asset") != std::string::npos);

    test::write(scene, original);
    edit(scene, "\"type\": \"Transform\"", "\"type\": \"Transfrom\"");
    std::string errors = generateErrors(dir.path());
    CHECK(errors.find("unknown component type \"Transfrom\"") != std::string::npos);
    CHECK(errors.find("needs a Transform") != std::string::npos);

    test::write(scene, original);
    edit(scene, "\"videoMode\": 0", "\"videoMode\": 3");
    CHECK(generateErrors(dir.path()).find("video mode 3 is not supported yet") != std::string::npos);

    test::write(scene, original);
    edit(scene, "\"frame\": 0", "\"frame\": 2");
    std::string frameErrors = generateErrors(dir.path());
    CHECK(frameErrors.find("\"frame\" of SpriteRenderer") != std::string::npos);
    CHECK(frameErrors.find("has only 1 frame") != std::string::npos);
}

TEST_CASE("M2.2: a sheet asset loads every frame's tiles and honors SpriteRenderer frame") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    // Two 8x8 frames side by side (red then green), same layout as test_assets.
    std::vector<std::uint8_t> rgba(16 * 8 * 4, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 16; ++x) {
            std::uint8_t* p = &rgba[(y * 16 + x) * 4];
            p[3] = 255;
            if (x < 8) p[0] = 248;
            else p[1] = 248;
        }
    }
    test::writePng(dir.path() / "assets" / "walk.png", 16, 8, rgba);
    test::write(dir.path() / "assets" / "walk.png.meta",
                "{\n  \"bpp\": 4,\n  \"format\": \"gbe.asset\",\n  \"formatVersion\": 1,\n"
                "  \"frameHeight\": 8,\n  \"frameWidth\": 8,\n"
                "  \"id\": \"ast_00000000000000f1\",\n  \"type\": \"sprite\"\n}\n");
    // Point Player at the sheet and start on frame 1.
    const std::string oldSprite = "\"sprite\": \"ast_9e8d7c6b5a493827\"";
    std::string scene = test::read(dir.path() / "scenes" / "Main.scene");
    auto at = scene.find(oldSprite);
    REQUIRE(at != std::string::npos);
    scene.replace(at, oldSprite.size(), "\"frame\": 1, \"sprite\": \"ast_00000000000000f1\"");
    test::write(dir.path() / "scenes" / "Main.scene", scene);

    Diagnostics diags;
    auto project = model::loadProject(dir.path(), diags);
    REQUIRE_MESSAGE(project, diags.format());
    auto ir = codegen::lowerProject(*project, diags);
    REQUIRE_MESSAGE(ir, diags.format());
    REQUIRE(ir->assets.size() == 2);
    // walk.png sorts after robot.png.
    CHECK(ir->assets[1].path == "assets/walk.png");
    CHECK(ir->assets[1].data.frameCount == 2);
    CHECK(ir->assets[1].data.tileCount() == 2);
    REQUIRE(ir->scenes[0].objects[0].sprite);
    CHECK(ir->scenes[0].objects[0].sprite->frame == 1);
    REQUIRE(ir->scenes[0].placements.size() == 1);
    CHECK(ir->scenes[0].placements[0].firstTile == 0);

    auto files = codegen::emitProject(*ir);
    std::string sceneCpp;
    for (const auto& f : files)
        if (f.name == "gen_scene_main.cpp") sceneCpp = f.content;
    // Frame 1 of an 8x8 sheet (1 tile per frame) → OAM tile index 1.
    CHECK(sceneCpp.find(".tile = 1,") != std::string::npos);
    CHECK(sceneCpp.find(".frame = 1,") != std::string::npos);
    CHECK(sceneCpp.find(".frame_count = 2,") != std::string::npos);
    CHECK(sceneCpp.find("set_tile(0, objects[0].tile_index())") != std::string::npos);
}

TEST_CASE("objects, parents and several sprites get their own entries, tiles and banks") {
    test::TempDir dir;
    test::copyProject(test::sampleDir(), dir.path());
    // A second, 8x8 one-color sprite, and two more objects: a child of Player that
    // reuses the robot, and one showing the new sprite.
    test::writePng(dir.path() / "assets" / "dot.png", 8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 255));
    test::write(dir.path() / "assets" / "dot.png.meta",
                "{\n  \"bpp\": 4,\n  \"format\": \"gbe.asset\",\n  \"formatVersion\": 1,\n"
                "  \"id\": \"ast_00000000000000d0\",\n  \"type\": \"sprite\"\n}\n");
    const std::string extra =
        ",\n    {\n      \"components\": [\n"
        "        {\"id\": \"cmp_00000000000000a1\", \"position\": [10, 5], \"type\": \"Transform\"},\n"
        "        {\"id\": \"cmp_00000000000000a2\", \"sprite\": \"ast_9e8d7c6b5a493827\", \"type\": \"SpriteRenderer\"}\n"
        "      ],\n      \"id\": \"obj_00000000000000a0\",\n      \"name\": \"Buddy\",\n"
        "      \"parent\": \"obj_7f3a91c2d4e5b610\"\n    },\n"
        "    {\n      \"components\": [\n"
        "        {\"id\": \"cmp_00000000000000b1\", \"position\": [0, 0], \"type\": \"Transform\"},\n"
        "        {\"id\": \"cmp_00000000000000b2\", \"priority\": 0, \"sprite\": \"ast_00000000000000d0\", \"type\": \"SpriteRenderer\"}\n"
        "      ],\n      \"id\": \"obj_00000000000000b0\",\n      \"name\": \"Dot\",\n      \"parent\": null\n    }\n  ],";
    edit(dir.path() / "scenes" / "Main.scene", "\n    }\n  ],", "\n    }" + extra);

    Diagnostics diags;
    auto project = model::loadProject(dir.path(), diags);
    REQUIRE_MESSAGE(project, diags.format());
    auto ir = codegen::lowerProject(*project, diags);
    REQUIRE_MESSAGE(ir, diags.format());

    REQUIRE(ir->assets.size() == 2);
    CHECK(ir->assets[0].ident == "dot");  // sorted by path: dot.png before robot.png
    const codegen::SceneIR& scene = ir->scenes[0];
    REQUIRE(scene.objects.size() == 3);
    CHECK(scene.objects[1].x == 110);  // 100 + 10 from the parent
    CHECK(scene.objects[1].y == 65);
    CHECK(scene.objects[0].sprite->oamIndex == 0);
    CHECK(scene.objects[1].sprite->oamIndex == 1);
    CHECK(scene.objects[2].sprite->oamIndex == 2);
    REQUIRE(scene.placements.size() == 2);  // the robot is loaded once
    CHECK(scene.placements[0].firstTile == 0);
    CHECK(scene.placements[1].firstTile == 4);  // after the robot's 4 tiles
    CHECK(scene.placements[1].bank == 1);
    CHECK(ir->modules == std::vector<std::string>{"core", "sprites"});

    auto files = codegen::emitProject(*ir);
    std::string sceneCpp;
    for (const auto& f : files)
        if (f.name == "gen_scene_main.cpp") sceneCpp = f.content;
    CHECK(sceneCpp.find("//   sprite tile 4           dot") != std::string::npos);
    std::string unwrapped = sceneCpp;  // join wrapped comment lines back into sentences
    for (size_t at; (at = unwrapped.find("\n    // ")) != std::string::npos;) unwrapped.replace(at, 8, " ");
    CHECK(unwrapped.find("relative to its parent \"Player\"; this is the resulting screen position.") !=
          std::string::npos);
    for (const auto& f : files) {
        size_t start = 0;
        while (start < f.content.size()) {
            size_t end = f.content.find('\n', start);
            std::string line = f.content.substr(start, end - start);
            bool isComment = line.find("//") != std::string::npos && line.find("// tile") == std::string::npos;
            if (isComment) CHECK_MESSAGE(line.size() <= 80, f.name, ": ", line);
            start = end + 1;
        }
    }
}

TEST_CASE("the sample's scaffolding matches the templates gbe new uses") {
    codegen::TemplateVars vars = {
        {"project_name", "hello_sprite"}, {"target", "hello_sprite"}, {"runtime_path", "../../runtime"}};
    CHECK(codegen::renderTemplate("scaffold/Makefile.tmpl", vars) == test::read(test::sampleDir() / "Makefile"));
    CHECK(codegen::renderTemplate("scaffold/main_cpp.tmpl", vars) == test::read(test::sampleDir() / "main.cpp"));
}

TEST_CASE("M2.1 acceptance 7: a property the script no longer has is a warning, not a crash") {
    test::TempDir dir;
    test::copyProject(test::moveSampleDir(), dir.path());
    edit(dir.path() / "scenes" / "Main.scene", "\"properties\": {}",
         "\"properties\": {\"old_speed\": \"2.0\", \"speed\": \"2.25\"}");

    Diagnostics diags;
    auto result = codegen::generateProject(dir.path(), diags);
    REQUIRE_MESSAGE(result, diags.format());
    CHECK(diags.format().find("sets \"old_speed\"") != std::string::npos);
    CHECK(diags.format().find("the value is ignored") != std::string::npos);
    CHECK_FALSE(diags.hasErrors());
    std::string scene = test::read(dir.path() / "generated" / "gen_scene_main.cpp");
    CHECK(scene.find("gbe::fixed::from_raw(576)") != std::string::npos);  // 2.25 still applied
    CHECK(scene.find("old_speed") == std::string::npos);
}
