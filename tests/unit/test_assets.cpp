#include "doctest.h"
#include "gbe/assets/sprite_converter.hpp"
#include "test_helpers.hpp"

using namespace gbe;

TEST_CASE("M1.2 acceptance 6: robot.png gives exactly the tiles and palette verified in M1.1") {
    // Expected values: tools/png_to_gba_reference.py, shown correctly by the M1.1
    // ROM in mGBA and on a real GBA.
    const std::array<std::uint16_t, 16> palette = {0x0000, 0x1CFB, 0x1463, 0x7BBC, 0x4A0F, 0x7325};
    const std::vector<std::uint32_t> tiles = {
        0x10000000, 0x20000000, 0x22220000, 0x44332000, 0x44432000, 0x25542000, 0x25542000, 0x44442000,
        0x00000001, 0x00000002, 0x00002222, 0x00024444, 0x00024444, 0x00024552, 0x00024552, 0x00024444,
        0x22242000, 0x22220000, 0x44442200, 0x44432420, 0x44442420, 0x44420220, 0x02420000, 0x02220000,
        0x00024222, 0x00002222, 0x00224444, 0x00242444, 0x02424444, 0x02202444, 0x00002420, 0x00002220,
    };
    Diagnostics diags;
    auto sprite = assets::convertSpriteFile(test::sampleDir() / "assets" / "robot.png", "assets/robot.png", diags);
    REQUIRE_MESSAGE(sprite, diags.format());
    CHECK(sprite->width == 16);
    CHECK(sprite->height == 16);
    CHECK(sprite->colorCount == 5);
    CHECK(sprite->palette == palette);
    CHECK(sprite->tiles == tiles);
    CHECK(sprite->objSize.shape == 0);
    CHECK(sprite->objSize.size == 1);
}

TEST_CASE("M1.2 acceptance 9: too many colors is a clear error naming the file and the count") {
    test::TempDir dir;
    std::vector<std::uint8_t> rgba(8 * 8 * 4, 255);
    for (int i = 0; i < 64; ++i) {
        // 17 distinct colors (after reduction to 5 bits), the rest repeats color 0.
        int color = i < 17 ? i : 0;
        rgba[i * 4 + 0] = static_cast<std::uint8_t>(color * 8);
        rgba[i * 4 + 1] = 0;
        rgba[i * 4 + 2] = 0;
    }
    test::writePng(dir.path() / "busy.png", 8, 8, rgba);
    Diagnostics diags;
    CHECK_FALSE(assets::convertSpriteFile(dir.path() / "busy.png", "assets/busy.png", diags));
    std::string message = diags.format();
    CHECK(message.find("assets/busy.png") != std::string::npos);
    CHECK(message.find("uses 17 colors") != std::string::npos);
    CHECK(message.find("at most 15") != std::string::npos);
}

TEST_CASE("colors that only differ below the GBA's precision count once") {
    test::TempDir dir;
    std::vector<std::uint8_t> rgba(8 * 8 * 4, 255);
    for (int i = 0; i < 64; ++i) rgba[i * 4 + 0] = static_cast<std::uint8_t>(200 + (i % 8));  // 200..207 -> 25
    test::writePng(dir.path() / "near.png", 8, 8, rgba);
    Diagnostics diags;
    auto sprite = assets::convertSpriteFile(dir.path() / "near.png", "near.png", diags);
    REQUIRE(sprite);
    CHECK(sprite->colorCount == 1);
}

TEST_CASE("transparency, sizes and non-PNG files") {
    test::TempDir dir;
    // Left half transparent (alpha 0), right half opaque white: index 0 then 1.
    std::vector<std::uint8_t> rgba(8 * 8 * 4, 255);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 4; ++x) rgba[(y * 8 + x) * 4 + 3] = 0;
    test::writePng(dir.path() / "half.png", 8, 8, rgba);
    Diagnostics diags;
    auto sprite = assets::convertSpriteFile(dir.path() / "half.png", "half.png", diags);
    REQUIRE(sprite);
    CHECK(sprite->tiles[0] == 0x11110000);  // leftmost pixel = lowest 4 bits

    test::writePng(dir.path() / "odd.png", 12, 12, std::vector<std::uint8_t>(12 * 12 * 4, 255));
    Diagnostics size;
    CHECK_FALSE(assets::convertSpriteFile(dir.path() / "odd.png", "odd.png", size));
    CHECK(size.format().find("12x12 pixels is not a GBA sprite size") != std::string::npos);

    test::write(dir.path() / "fake.png", "GIF89a...");
    Diagnostics fake;
    CHECK_FALSE(assets::convertSpriteFile(dir.path() / "fake.png", "fake.png", fake));
    CHECK(fake.format().find("is not a PNG file") != std::string::npos);

    CHECK(assets::objSizeFor(32, 8)->shape == 1);
    CHECK(assets::objSizeFor(8, 32)->size == 1);
    CHECK_FALSE(assets::objSizeFor(64, 8));
}
