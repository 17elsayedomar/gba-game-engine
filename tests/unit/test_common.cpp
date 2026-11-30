#include "doctest.h"
#include "gbe/codegen/template.hpp"
#include "gbe/common/ids.hpp"
#include "gbe/common/json_writer.hpp"
#include "gbe/common/text.hpp"

using nlohmann::json;

TEST_CASE("canonical JSON: sorted keys, flat arrays inline, nested arrays expanded") {
    json value = {{"b", {1, 2}}, {"a", json::array({json{{"z", nullptr}}})}, {"c", json::object()}, {"d", "x\"y"}};
    CHECK(gbe::writeCanonicalJson(value) ==
          "{\n"
          "  \"a\": [\n"
          "    {\n"
          "      \"z\": null\n"
          "    }\n"
          "  ],\n"
          "  \"b\": [1, 2],\n"
          "  \"c\": {},\n"
          "  \"d\": \"x\\\"y\"\n"
          "}\n");
}

TEST_CASE("comment wrapping stays within 80 columns and keeps every word") {
    std::string text =
        "Palette: 16 colors in GBA format (5 bits each of blue, green, red). Index 0 is transparent; indices 1-5 "
        "are the image's colors in order of first appearance.";
    std::string wrapped = gbe::wrapComment("    ", text);
    CHECK(wrapped ==
          "    // Palette: 16 colors in GBA format (5 bits each of blue, green, red). Index\n"
          "    // 0 is transparent; indices 1-5 are the image's colors in order of first\n"
          "    // appearance.\n");
    // A word longer than a line is kept whole rather than broken.
    CHECK(gbe::wrapComment("", std::string(90, 'x')) == "// " + std::string(90, 'x') + "\n");
}

TEST_CASE("rule comments are padded to exactly 80 columns") {
    CHECK(gbe::ruleComment("", "Sprite \"robot\"").size() == 80);
    CHECK(gbe::ruleComment("    ", "GameObject \"Player\"").size() == 80);
    CHECK(gbe::ruleComment("", std::string(100, 'n')).substr(108) == "---");  // over-long: 3 dashes
}

TEST_CASE("names become safe C++ identifiers") {
    CHECK(gbe::toIdentifier("robot") == "robot");
    CHECK(gbe::toIdentifier("My Hero-2.png") == "my_hero_2_png");
    CHECK(gbe::toIdentifier("2player") == "n2player");
    CHECK(gbe::toIdentifier("class") == "class_");
    CHECK(gbe::toIdentifier("***") == "unnamed");
    CHECK(gbe::toPascalCase("my_hero_2") == "MyHero2");
    CHECK(gbe::commentSafe("a\nb\tc") == "a b c");
}

TEST_CASE("hex formatting and IDs") {
    CHECK(gbe::hex4(0x1cfb) == "0x1CFB");
    CHECK(gbe::hex8(1) == "0x00000001");
    std::string id = gbe::newId("obj");
    CHECK(gbe::isValidId(id, "obj"));
    CHECK_FALSE(gbe::isValidId(id, "cmp"));
    CHECK_FALSE(gbe::isValidId("obj_123", "obj"));
    CHECK_FALSE(gbe::isValidId("obj_7F3A91C2D4E5B610", "obj"));  // upper case is not canonical
    CHECK(gbe::newId("obj") != id);
}

TEST_CASE("templates: substitution, empty-line removal, comment paragraphs") {
    using gbe::codegen::renderTemplateText;
    CHECK(renderTemplateText("a {{x}} b\n", {{"x", "1"}}, "t") == "a 1 b\n");
    CHECK(renderTemplateText("a\n  {{x}}\nb\n", {{"x", ""}}, "t") == "a\nb\n");
    CHECK(renderTemplateText("  //~ one {{x}}\n  //~ three\n", {{"x", "two"}}, "t") == "  // one two three\n");
    // Values are inserted literally, never expanded again.
    CHECK(renderTemplateText("{{x}}\n", {{"x", "{{y}}"}}, "t") == "{{y}}\n");
    CHECK_THROWS_AS(renderTemplateText("{{missing}}\n", {}, "t"), std::logic_error);
}
