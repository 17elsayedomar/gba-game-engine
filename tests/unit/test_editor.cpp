// Tests of the editor's document (core/editor): everything the editor does,
// without opening a window.

#include <sstream>

#include "doctest.h"
#include "gbe/assets/sprite_converter.hpp"
#include "gbe/codegen/project_ops.hpp"
#include "gbe/editor/document.hpp"
#include "test_helpers.hpp"

using namespace gbe;
using editor::Document;
using editor::Point;

namespace {

Document openCopyOfSample(const fs::path& folder) {
    test::copyProject(test::sampleDir(), folder);
    Diagnostics diags;
    auto doc = Document::open(folder, diags);
    REQUIRE_MESSAGE(doc, diags.format());
    return std::move(*doc);
}

std::string playerId(const Document& doc) {
    for (const auto& o : doc.scene().objects) {
        if (o.name == "Player") return o.id;
    }
    FAIL("no Player");
    return "";
}

Point screenPos(const Document& doc, const std::string& id) {
    return editor::worldPosition(doc.scene(), *editor::findObject(doc.scene(), id));
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) out.push_back(line);
    return out;
}

}  // namespace

TEST_CASE("M1.3 acceptance 1 (core part): new project, import, object, SpriteRenderer, without typing code") {
    test::TempDir dir;
    const fs::path root = dir.path() / "Game";
    Diagnostics diags;
    REQUIRE_MESSAGE(codegen::createProject(root, "Game", test::engineRuntime(), diags), diags.format());
    auto doc = Document::open(root, diags);
    REQUIRE_MESSAGE(doc, diags.format());

    auto robot = doc->importSprite(test::sampleDir() / "assets" / "robot.png", diags);
    REQUIRE_MESSAGE(robot, diags.format());
    CHECK(Document::assetName(*robot) == "robot");
    CHECK(fs::exists(root / "assets" / "robot.png.meta"));

    std::string id = doc->createObject(doc->uniqueObjectName("GameObject"), 100, 60);
    REQUIRE(doc->addComponent(id, "SpriteRenderer", robot->id, diags));
    CHECK(editor::spriteOf(*editor::findObject(doc->scene(), id)) == robot->id);
    CHECK(doc->isModified());

    REQUIRE(doc->save(diags));
    CHECK_FALSE(doc->isModified());
    REQUIRE_MESSAGE(doc->generate(diags), diags.format());
    std::string scene = test::read(root / "generated" / "gen_scene_main.cpp");
    CHECK(scene.find("sprite \"robot\" (16x16)") != std::string::npos);
    CHECK(scene.find(".x = 100,") != std::string::npos);
}

TEST_CASE("M1.3 acceptance 3: undo and redo of create, move and add-component") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    const std::string original = model::serializeScene(doc.scene());
    Diagnostics diags;

    std::string id = doc.createObject("Enemy", 10, 20);
    CHECK(doc.undoText() == "Create Enemy");
    // A drag = many moves with one session = one undo step.
    int drag = doc.newSession();
    for (int x = 11; x <= 40; ++x) doc.moveObject(id, {x, 20}, drag);
    CHECK(doc.undoText() == "Move Enemy");
    CHECK(doc.addComponent(id, "SpriteRenderer", doc.project().assets[0].id, diags));
    CHECK(screenPos(doc, id) == Point{40, 20});
    const std::string edited = model::serializeScene(doc.scene());

    REQUIRE(doc.undo());  // add component
    CHECK(editor::spriteOf(*editor::findObject(doc.scene(), id)).empty());
    REQUIRE(doc.undo());  // the whole drag at once
    CHECK(screenPos(doc, id) == Point{10, 20});
    REQUIRE(doc.undo());  // create
    CHECK(editor::findObject(doc.scene(), id) == nullptr);
    CHECK_FALSE(doc.canUndo());
    CHECK(model::serializeScene(doc.scene()) == original);
    CHECK_FALSE(doc.isModified());  // back to exactly what is on disk

    while (doc.canRedo()) doc.redo();
    CHECK(model::serializeScene(doc.scene()) == edited);

    // A new edit after an undo throws away the redo steps.
    doc.undo();
    doc.renameObject(id, "Boss", diags);
    CHECK_FALSE(doc.canRedo());
}

TEST_CASE("edits that change nothing are not undo steps; separate drags are separate steps") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    std::string id = playerId(doc);
    CHECK_FALSE(doc.moveObject(id, {100, 60}, doc.newSession()));
    CHECK_FALSE(doc.canUndo());

    doc.moveObject(id, {101, 60}, doc.newSession());
    doc.moveObject(id, {102, 60}, doc.newSession());
    doc.undo();
    CHECK(screenPos(doc, id) == Point{101, 60});
}

TEST_CASE("M1.3 acceptance 4: save, close, reopen gives the identical scene") {
    test::TempDir dir;
    std::string saved;
    {
        Document doc = openCopyOfSample(dir.path());
        Diagnostics diags;
        std::string id = doc.createObject("Coin", 30, 40);
        doc.addComponent(id, "SpriteRenderer", doc.project().assets[0].id, diags);
        doc.moveObject(playerId(doc), {150, 90}, doc.newSession());
        REQUIRE(doc.save(diags));
        saved = model::serializeScene(doc.scene());
        CHECK(test::read(dir.path() / "scenes" / "Main.scene") == saved);
    }
    Diagnostics diags;
    auto reopened = Document::open(dir.path(), diags);
    REQUIRE_MESSAGE(reopened, diags.format());
    CHECK(model::serializeScene(reopened->scene()) == saved);
    CHECK_FALSE(reopened->isModified());
}

TEST_CASE("M1.3 acceptance 6: moving to (150, 90) changes only the position lines of the generated scene") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    Diagnostics diags;
    REQUIRE(doc.generate(diags));
    auto before = test::readTree(dir.path() / "generated");

    REQUIRE(doc.moveObject(playerId(doc), {150, 90}, doc.newSession()));
    REQUIRE(doc.generate(diags));  // from the unsaved state, like Play
    auto after = test::readTree(dir.path() / "generated");
    CHECK(test::read(dir.path() / "scenes" / "Main.scene").find("[100, 60]") != std::string::npos);

    REQUIRE(before.size() == after.size());
    for (const auto& [name, content] : before) {
        if (name != "gen_scene_main.cpp") CHECK_MESSAGE(after.at(name) == content, name);
    }
    auto a = lines(before.at("gen_scene_main.cpp")), b = lines(after.at("gen_scene_main.cpp"));
    REQUIRE(a.size() == b.size());
    std::vector<std::string> changed;
    for (size_t i = 0; i < a.size(); ++i) {
        if (a[i] != b[i]) changed.push_back(b[i]);
    }
    // The comment "Starts at pixel (150, 90)." and the .x / .y lines.
    REQUIRE(changed.size() == 3);
    CHECK(changed[0].find("(150, 90)") != std::string::npos);
    CHECK(changed[1] == "        .x = 150,");
    CHECK(changed[2] == "        .y = 90,");
}

TEST_CASE("Generated code preview matches what generate would write, without touching disk") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    Diagnostics diags;
    auto preview = doc.previewGenerated(diags);
    REQUIRE_MESSAGE(preview, diags.format());
    REQUIRE(doc.generate(diags));
    auto onDisk = test::readTree(dir.path() / "generated");
    REQUIRE(preview->size() == onDisk.size());
    for (const auto& file : *preview) {
        REQUIRE_MESSAGE(onDisk.count(file.name), file.name);
        CHECK_MESSAGE(onDisk.at(file.name) == file.content, file.name);
    }
}

TEST_CASE("M1.3 acceptance 9: resource usage of the sample scene") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    Diagnostics diags;
    auto usage = doc.resources(diags);
    REQUIRE_MESSAGE(usage, diags.format());
    CHECK(usage->sprites == 1);
    CHECK(usage->tiles == 4);  // 16x16 = 2x2 tiles
    CHECK(usage->banks == 1);

    // Two objects with the same sprite share its tiles and palette.
    std::string id = doc.createObject("Copy", 0, 0);
    doc.addComponent(id, "SpriteRenderer", doc.project().assets[0].id, diags);
    usage = doc.resources(diags);
    REQUIRE(usage);
    CHECK(usage->sprites == 2);
    CHECK(usage->tiles == 4);
    CHECK(usage->banks == 1);
}

TEST_CASE("children: moving uses screen positions, deleting takes the children along") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    std::string parent = playerId(doc);
    std::string child = doc.createObject("Hat", 0, -8);
    // Make it a child of Player through the file format (no parenting UI yet).
    model::Scene scene = doc.scene();
    for (auto& o : scene.objects) {
        if (o.id == child) o.parent = parent;
    }
    test::write(dir.path() / "scenes" / "Main.scene", model::serializeScene(scene));
    Diagnostics diags;
    auto reopened = Document::open(dir.path(), diags);
    REQUIRE(reopened);
    CHECK(screenPos(*reopened, child) == Point{100, 52});

    reopened->moveObject(child, {110, 50}, reopened->newSession());
    CHECK(editor::localPosition(*editor::findObject(reopened->scene(), child)) == Point{10, -10});

    reopened->deleteObject(parent);
    CHECK(reopened->scene().objects.empty());
    reopened->undo();
    CHECK(reopened->scene().objects.size() == 2);
}

TEST_CASE("component rules give clear messages") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    Diagnostics diags;
    std::string player = playerId(doc);
    const auto& transform = *editor::findComponent(*editor::findObject(doc.scene(), player), "Transform");
    CHECK_FALSE(doc.removeComponent(player, transform.id, diags));
    CHECK(diags.format().find("remove the SpriteRenderer") != std::string::npos);

    std::string empty = doc.createObject("Empty", 0, 0);
    const auto& emptyTransform = *editor::findComponent(*editor::findObject(doc.scene(), empty), "Transform");
    REQUIRE(doc.removeComponent(empty, emptyTransform.id, diags));
    CHECK_FALSE(doc.addComponent(empty, "SpriteRenderer", doc.project().assets[0].id, diags));
    CHECK(diags.format().find("needs a Transform") != std::string::npos);
    CHECK_FALSE(doc.addComponent(player, "SpriteRenderer", doc.project().assets[0].id, diags));
    CHECK(diags.format().find("already has a SpriteRenderer") != std::string::npos);
    CHECK_FALSE(doc.renameObject(player, "", diags));
    CHECK(doc.uniqueObjectName("Player") == "Player 2");

    REQUIRE(doc.addComponent(player, "BoxCollider", "", diags));
    const auto* box = editor::findComponent(*editor::findObject(doc.scene(), player), "BoxCollider");
    REQUIRE(box);
    CHECK(box->fields["size"] == nlohmann::json::array({16, 16}));
    CHECK(box->fields["solid"] == true);
    CHECK(box->fields["static"] == false);
    CHECK_FALSE(doc.addComponent(player, "BoxCollider", "", diags));
    CHECK(diags.format().find("already has a BoxCollider") != std::string::npos);

    // Transform blocked by BoxCollider when there is no SpriteRenderer.
    std::string wall = doc.createObject("Wall", 8, 8);
    REQUIRE(doc.addComponent(wall, "BoxCollider", "", diags));
    const auto& wallTransform = *editor::findComponent(*editor::findObject(doc.scene(), wall), "Transform");
    CHECK_FALSE(doc.removeComponent(wall, wallTransform.id, diags));
    CHECK(diags.format().find("remove the BoxCollider") != std::string::npos);
}

TEST_CASE("field edits merge per session and are undoable") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    std::string player = playerId(doc);
    const std::string renderer = editor::findComponent(*editor::findObject(doc.scene(), player), "SpriteRenderer")->id;
    int session = doc.newSession();
    Diagnostics diags;
    doc.setComponentField(player, renderer, "priority", 2, session, diags);
    doc.setComponentField(player, renderer, "priority", 3, session, diags);
    CHECK(editor::findComponent(*editor::findObject(doc.scene(), player), "SpriteRenderer")->fields["priority"] == 3);
    doc.undo();
    CHECK(editor::findComponent(*editor::findObject(doc.scene(), player), "SpriteRenderer")->fields["priority"] == 1);
    CHECK_FALSE(doc.canUndo());
}

TEST_CASE("M2.2: Inspector Frame is undoable and rejects out-of-range values") {
    test::TempDir dir;
    Document doc = openCopyOfSample(dir.path());
    // Two 8x8 frames (red | green), same sheet as the converter tests.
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
    // Reload so the new asset is in the project list.
    Diagnostics openDiags;
    auto reopened = Document::open(dir.path(), openDiags);
    REQUIRE_MESSAGE(reopened, openDiags.format());
    doc = std::move(*reopened);

    std::string player = playerId(doc);
    const std::string renderer = editor::findComponent(*editor::findObject(doc.scene(), player), "SpriteRenderer")->id;
    Diagnostics diags;
    REQUIRE(doc.setComponentField(player, renderer, "sprite", "ast_00000000000000f1", 0, diags));
    REQUIRE(doc.setComponentField(player, renderer, "frame", 1, 0, diags));
    CHECK(editor::frameOf(*editor::findObject(doc.scene(), player)) == 1);
    doc.undo();  // frame back to 0
    CHECK(editor::frameOf(*editor::findObject(doc.scene(), player)) == 0);

    Diagnostics bad;
    CHECK_FALSE(doc.setComponentField(player, renderer, "frame", 2, 0, bad));
    CHECK(bad.format().find("has only 2 frames") != std::string::npos);
    CHECK(editor::frameOf(*editor::findObject(doc.scene(), player)) == 0);

    // Frame 1 of the sheet must decode to green (palette index 2), not red.
    const assets::ConvertedSprite* walk = doc.sprite("ast_00000000000000f1");
    REQUIRE(walk);
    assets::Image frame1 = assets::toImage(*walk, 1);
    REQUIRE(frame1.width == 8);
    CHECK(frame1.rgba[0] == 0);
    CHECK(frame1.rgba[1] == 255);  // green expanded from 31
    CHECK(frame1.rgba[2] == 0);
    CHECK(frame1.rgba[3] == 255);
}

TEST_CASE("M3.1: background tilemap is editable, undoable, and converts for preview") {
    test::TempDir dir;
    test::copyProject(test::tileSampleDir(), dir.path());
    Diagnostics diags;
    auto opened = Document::open(dir.path(), diags);
    REQUIRE_MESSAGE(opened, diags.format());
    Document doc = std::move(*opened);

    REQUIRE(doc.scene().backgroundTilemap);
    CHECK(*doc.scene().backgroundTilemap == "ast_b1c2d3e4f5061728");
    const assets::ConvertedTilemap* map = doc.tilemap("ast_b1c2d3e4f5061728");
    REQUIRE(map);
    CHECK(map->uniqueTileCount() == 2);
    CHECK(map->sourceWidth == 240);
    CHECK(map->sourceHeight == 160);
    assets::Image preview = assets::rasterizeTilemap(*map);
    CHECK(preview.width == 240);
    CHECK(preview.height == 160);
    CHECK(preview.rgba[0 + 3] == 255);  // first pixel of tile 0 is opaque red-ish

    REQUIRE(doc.setBackgroundTilemap("", diags));
    CHECK_FALSE(doc.scene().backgroundTilemap.has_value());
    CHECK(doc.undoText() == "Clear background tilemap");
    REQUIRE(doc.undo());
    REQUIRE(doc.scene().backgroundTilemap);
    CHECK(*doc.scene().backgroundTilemap == "ast_b1c2d3e4f5061728");
}

TEST_CASE("the viewport preview shows exactly the GBA colors of the converted sprite") {
    Diagnostics diags;
    const fs::path png = test::sampleDir() / "assets" / "robot.png";
    auto original = assets::loadPng(png, "robot.png", diags);
    auto converted = assets::convertSpriteFile(png, "robot.png", diags);
    REQUIRE(original);
    REQUIRE(converted);
    assets::Image preview = assets::toImage(*converted);
    REQUIRE(preview.width == original->width);
    REQUIRE(preview.rgba.size() == original->rgba.size());
    auto gba = [](std::uint8_t c) { return static_cast<std::uint8_t>(((c >> 3) << 3) | ((c >> 3) >> 2)); };
    for (size_t i = 0; i < original->rgba.size(); i += 4) {
        bool opaque = original->rgba[i + 3] >= 128;
        CHECK(preview.rgba[i + 3] == (opaque ? 255 : 0));
        if (!opaque) continue;
        for (size_t c = 0; c < 3; ++c) CHECK(preview.rgba[i + c] == gba(original->rgba[i + c]));
    }
}
