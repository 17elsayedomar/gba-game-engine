// The GBE_PROPERTY scanner and script property values (M2.1, D-017).

#include <string>

#include "doctest/doctest.h"
#include "gbe/scripts/scripts.hpp"

using namespace gbe;
using scripts::PropertyType;

namespace {

const char* kPlayer = R"(#pragma once
#include "gbe/script.hpp"

// A comment mentioning struct Other { and GBE_PROPERTY(nonsense) is ignored.
/* So is this block:
   GBE_PROPERTY(float, wrong, "x", "y")
*/
struct PlayerController {
    GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame // per frame")
    GBE_PROPERTY(int, lives, "-3", "Lives")  // a trailing comment is fine
    GBE_PROPERTY( bool , can_jump , "true" , "" );

    int not_a_property = 4;
    void update(gbe::Object& self);
};
)";

std::string errors(const Diagnostics& diags) { return diags.format(); }

}  // namespace

TEST_CASE("scanner: reads properties in order with type, default, help and line") {
    Diagnostics diags;
    auto info = scripts::scanHeader(kPlayer, "scripts/player_controller.hpp", diags);
    REQUIRE_MESSAGE(info, errors(diags));
    CHECK(diags.items().empty());
    CHECK(info->name == "PlayerController");
    CHECK(info->header == "scripts/player_controller.hpp");
    REQUIRE(info->properties.size() == 3);
    const scripts::Property& speed = info->properties[0];
    CHECK(speed.type == PropertyType::Fixed);
    CHECK(speed.name == "speed");
    CHECK(speed.defaultText == "1.5");
    CHECK(speed.help == "Pixels moved per frame // per frame");
    CHECK(speed.line == 9);
    CHECK(info->properties[1].type == PropertyType::Int);
    CHECK(info->properties[1].defaultText == "-3");
    CHECK(info->properties[2].type == PropertyType::Bool);
    CHECK(info->properties[2].name == "can_jump");
    CHECK(info->findProperty("lives") == &info->properties[1]);
    CHECK(info->findProperty("not_a_property") == nullptr);
}

TEST_CASE("scanner: a header without a matching struct or properties is not a script") {
    Diagnostics diags;
    CHECK(!scripts::scanHeader("#pragma once\nint helper();\n", "scripts/helpers.hpp", diags));
    CHECK(!scripts::scanHeader("struct Other {};\n", "scripts/helpers.hpp", diags));
    CHECK(diags.items().empty());
}

TEST_CASE("scanner: bad lines are errors with file and line") {
    struct Case {
        const char* line;
        const char* expected;
    };
    const Case cases[] = {
        {R"(GBE_PROPERTY(float, speed, "1.5", "help"))", "type \"float\" is not supported"},
        {R"(GBE_PROPERTY(gbe::fixed, speed, 1.5, "help"))", "could not read this GBE_PROPERTY"},
        {R"(GBE_PROPERTY(gbe::fixed, speed, "1.5"))", "could not read this GBE_PROPERTY"},
        {R"(GBE_PROPERTY(gbe::fixed, speed,)", "could not read this GBE_PROPERTY"},
        {R"(GBE_PROPERTY(gbe::fixed, speed, "0.1", "help"))", "closest values are 0.09765625 and 0.1015625"},
        {R"(GBE_PROPERTY(int, lives, "three", "help"))", "is not a whole number"},
        {R"(GBE_PROPERTY(bool, on, "yes", "help"))", "must be true or false"},
        {R"(GBE_PROPERTY(gbe::fixed, speed, "a\"b", "help"))", "could not read this GBE_PROPERTY"},
    };
    for (const Case& c : cases) {
        CAPTURE(c.line);
        std::string text = std::string("struct Mover {\n    ") + c.line + "\n};\n";
        Diagnostics diags;
        CHECK(!scripts::scanHeader(text, "scripts/mover.hpp", diags));
        REQUIRE(diags.items().size() == 1);
        CHECK(diags.items()[0].file == "scripts/mover.hpp");
        CHECK(diags.items()[0].line == 2);
        CHECK(diags.items()[0].message.find(c.expected) != std::string::npos);
    }

    Diagnostics twice;
    CHECK(!scripts::scanHeader("struct Mover {\nGBE_PROPERTY(int, a, \"1\", \"\")\nGBE_PROPERTY(bool, a, \"true\", \"\")\n};\n",
                               "scripts/mover.hpp", twice));
    CHECK(twice.format().find("scripts/mover.hpp:3: \"a\" is declared twice") != std::string::npos);

    Diagnostics wrongName;
    CHECK(!scripts::scanHeader("struct Player {\nGBE_PROPERTY(int, a, \"1\", \"\")\n};\n", "scripts/mover.hpp", wrongName));
    CHECK(wrongName.format().find("mover.hpp needs \"struct Mover\"") != std::string::npos);
}

TEST_CASE("scanner: script names and file names") {
    CHECK(scripts::fileStemFor("PlayerController") == "player_controller");
    CHECK(scripts::fileStemFor("HUDText") == "hud_text");
    CHECK(scripts::fileStemFor("Enemy2Brain") == "enemy2_brain");
    CHECK(scripts::isValidScriptName("PlayerController"));
    CHECK(!scripts::isValidScriptName("playerController"));
    CHECK(!scripts::isValidScriptName("Player Controller"));
    CHECK(!scripts::isValidScriptName("Player_Controller"));
    CHECK(!scripts::isValidScriptName(""));
}

TEST_CASE("script values: exact text, generated expressions, wrong types") {
    scripts::Property speed{PropertyType::Fixed, "speed", "1.5", "", 1};
    scripts::Property lives{PropertyType::Int, "lives", "3", "", 2};
    scripts::Property on{PropertyType::Bool, "on", "false", "", 3};
    CHECK(scripts::defaultValue(speed) == "1.5");
    CHECK(scripts::defaultValue(lives) == 3);
    CHECK(scripts::defaultValue(on) == false);

    Diagnostics diags;
    std::string text;
    CHECK(scripts::valueExpression(speed, "2.250", "s", "w", text, diags) == "gbe::fixed::from_raw(576)");
    CHECK(text == "2.25");
    CHECK(scripts::valueExpression(lives, 7, "s", "w", text, diags) == "7");
    CHECK(scripts::valueExpression(on, true, "s", "w", text, diags) == "true");
    CHECK(diags.items().empty());

    CHECK(!scripts::valueExpression(speed, 1.5, "s", "w", text, diags));  // a JSON number, not text
    CHECK(!scripts::valueExpression(speed, "0.3", "s", "w", text, diags));
    CHECK(!scripts::valueExpression(lives, "7", "s", "w", text, diags));
    CHECK(!scripts::valueExpression(on, 1, "s", "w", text, diags));
    CHECK(diags.items().size() == 4);

    CHECK(scripts::fixedText(384) == "1.5");
    CHECK(scripts::fixedText(-1) == "-0.00390625");
    CHECK(scripts::fixedText(0) == "0");
    CHECK(scripts::fixedText(-3072) == "-12");
}
