// Tests of script support in the editor's document (core/editor, D-017, M2.1):
// adding scripts, setting their values with undo, and the generated result.

#include "doctest.h"
#include "gbe/codegen/project_ops.hpp"
#include "gbe/editor/document.hpp"
#include "test_helpers.hpp"

using namespace gbe;
using editor::Document;

namespace {

// A new project with a robot-sprite "Player" at (100, 60) that runs PlayerController.
// Returns the Player's ID and the Script component's ID through the out parameters.
Document newPlayerProject(const fs::path& root, std::string& playerId, std::string& scriptId) {
    Diagnostics diags;
    REQUIRE_MESSAGE(codegen::createProject(root, "Game", test::engineRuntime(), diags), diags.format());
    auto doc = Document::open(root, diags);
    REQUIRE_MESSAGE(doc, diags.format());
    auto robot = doc->importSprite(test::sampleDir() / "assets" / "robot.png", diags);
    REQUIRE_MESSAGE(robot, diags.format());
    playerId = doc->createObject("Player", 100, 60);
    REQUIRE(doc->addComponent(playerId, "SpriteRenderer", robot->id, diags));
    REQUIRE_MESSAGE(doc->createScript("PlayerController", diags), diags.format());
    REQUIRE_MESSAGE(doc->addScript(playerId, "PlayerController", diags), diags.format());
    const model::GameObject* object = editor::findObject(doc->scene(), playerId);
    REQUIRE(object);
    scriptId.clear();
    for (const model::Component& c : object->components) {
        if (c.type == "Script") scriptId = c.id;
    }
    REQUIRE_MESSAGE(!scriptId.empty(), "no Script component");
    return std::move(*doc);
}

std::vector<std::string> lines(const std::string& text) {
    std::vector<std::string> out;
    std::string current;
    for (char ch : text) {
        if (ch == '\n') {
            out.push_back(current);
            current.clear();
        } else {
            current += ch;
        }
    }
    out.push_back(current);
    return out;
}

}  // namespace

TEST_CASE("M2.1 acceptance 3: a script value is set, undone and redone; the scene file keeps it") {
    test::TempDir dir;
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    Diagnostics diags;

    REQUIRE(doc.setScriptValue(playerId, scriptId, "speed", "2.25", doc.newSession(), diags));
    CHECK(doc.undoText() == "Change speed of Player");
    const model::GameObject* object = editor::findObject(doc.scene(), playerId);
    const model::Component* script = nullptr;
    for (const model::Component& c : object->components) {
        if (c.id == scriptId) script = &c;
    }
    REQUIRE(script);
    CHECK(script->fields["properties"]["speed"] == "2.25");

    REQUIRE(doc.undo());
    for (const model::Component& c : editor::findObject(doc.scene(), playerId)->components) {
        if (c.id == scriptId) CHECK(c.fields["properties"].empty());  // back to the script's defaults
    }
    REQUIRE(doc.redo());
    CHECK(doc.undoText() == "Change speed of Player");

    REQUIRE(doc.save(diags));
    Diagnostics reopen;
    auto reopened = Document::open(dir.path() / "Game", reopen);
    REQUIRE_MESSAGE(reopened, reopen.format());
    CHECK(model::serializeScene(reopened->scene()) == model::serializeScene(doc.scene()));
}

TEST_CASE("M2.1: wrong text is refused with a message and changes nothing") {
    test::TempDir dir;
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    const std::string before = model::serializeScene(doc.scene());
    const bool canUndoBefore = doc.canUndo();

    Diagnostics diags;
    CHECK_FALSE(doc.setScriptValue(playerId, scriptId, "speed", "0.1", doc.newSession(), diags));
    CHECK(diags.format().find("0.09765625") != std::string::npos);  // names the closest values
    CHECK(diags.format().find("0.1015625") != std::string::npos);

    Diagnostics words;
    CHECK_FALSE(doc.setScriptValue(playerId, scriptId, "speed", "fast", doc.newSession(), words));
    CHECK_FALSE(doc.setScriptValue(playerId, scriptId, "nope", "1", doc.newSession(), words));

    CHECK(model::serializeScene(doc.scene()) == before);
    CHECK(doc.canUndo() == canUndoBefore);
}

TEST_CASE("M2.1: createScript never overwrites a script the user may have edited") {
    test::TempDir dir;
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    const std::string mine = "// my own code\n";
    test::write(dir.path() / "Game" / "scripts" / "player_controller.cpp", mine);

    Diagnostics diags;
    CHECK_FALSE(doc.createScript("PlayerController", diags));
    CHECK(diags.format().find("never overwritten") != std::string::npos);
    CHECK(test::read(dir.path() / "Game" / "scripts" / "player_controller.cpp") == mine);
}

TEST_CASE("M2.1: a script file that disappears is reported, not crashed on") {
    test::TempDir dir;
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    fs::remove(dir.path() / "Game" / "scripts" / "player_controller.hpp");

    Diagnostics diags;
    CHECK_FALSE(doc.setScriptValue(playerId, scriptId, "speed", "1", doc.newSession(), diags));
    CHECK(diags.format().find("missing") != std::string::npos);
}

TEST_CASE("M2.1: int and bool properties accept their own text only") {
    test::TempDir dir;
    const fs::path root = dir.path() / "Game";
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    Diagnostics diags;
    test::write(root / "scripts" / "counter.hpp",
                "#pragma once\n"
                "#include \"gbe/script.hpp\"\n"
                "struct Counter {\n"
                "    GBE_PROPERTY(int, lives, \"3\", \"Lives at the start\")\n"
                "    GBE_PROPERTY(bool, visible, \"true\", \"Shown at the start\")\n"
                "    void update(gbe::Object& self);\n"
                "};\n");
    REQUIRE(doc.addScript(playerId, "Counter", diags));
    std::string counterId;
    for (const model::Component& c : editor::findObject(doc.scene(), playerId)->components) {
        if (c.type == "Script" && c.fields.value("script", "") == "Counter") counterId = c.id;
    }
    REQUIRE(!counterId.empty());

    CHECK(doc.setScriptValue(playerId, counterId, "lives", "5", doc.newSession(), diags));
    CHECK(doc.setScriptValue(playerId, counterId, "visible", "false", doc.newSession(), diags));
    CHECK_FALSE(doc.setScriptValue(playerId, counterId, "lives", "2.5", doc.newSession(), diags));
    CHECK_FALSE(doc.setScriptValue(playerId, counterId, "visible", "yes", doc.newSession(), diags));
    CHECK_FALSE(doc.addScript(playerId, "Counter", diags));  // already runs it
}

TEST_CASE("M2.1 acceptance 6 (script): changing speed changes only the value line of the generated code") {
    test::TempDir dir;
    std::string playerId, scriptId;
    Document doc = newPlayerProject(dir.path() / "Game", playerId, scriptId);
    Diagnostics diags;
    REQUIRE(doc.generate(diags));
    auto before = test::readTree(dir.path() / "Game" / "generated");

    REQUIRE(doc.setScriptValue(playerId, scriptId, "speed", "2.25", doc.newSession(), diags));
    REQUIRE(doc.generate(diags));
    auto after = test::readTree(dir.path() / "Game" / "generated");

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
    REQUIRE(changed.size() == 1);
    CHECK(changed[0].find("gbe::fixed::from_raw(576)") != std::string::npos);  // 2.25 x 256
}
