#include "doctest.h"
#include "gbe/assets/sheet_unpack.hpp"
#include "gbe/assets/sprite_converter.hpp"
#include "gbe/assets/tilemap_converter.hpp"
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

TEST_CASE("M2.2: a sheet is cut into frames with one shared palette") {
    test::TempDir dir;
    // 16x8 sheet = two 8x8 frames. Left: opaque red. Right: opaque green.
    // They share one palette (red then green in first-appearance order).
    std::vector<std::uint8_t> rgba(16 * 8 * 4, 0);
    for (int y = 0; y < 8; ++y) {
        for (int x = 0; x < 16; ++x) {
            std::uint8_t* p = &rgba[(y * 16 + x) * 4];
            p[3] = 255;
            if (x < 8) {
                p[0] = 248;  // red (GBA level 31)
            } else {
                p[1] = 248;  // green
            }
        }
    }
    test::writePng(dir.path() / "walk.png", 16, 8, rgba);

    Diagnostics diags;
    auto sprite = assets::convertSpriteFile(dir.path() / "walk.png", "assets/walk.png", diags, 8, 8);
    REQUIRE_MESSAGE(sprite, diags.format());
    CHECK(sprite->width == 8);
    CHECK(sprite->height == 8);
    CHECK(sprite->frameCount == 2);
    CHECK(sprite->tilesPerFrame() == 1);
    CHECK(sprite->tileCount() == 2);
    CHECK(sprite->colorCount == 2);
    CHECK(sprite->palette[1] == 0x001F);  // red BGR555
    CHECK(sprite->palette[2] == 0x03E0);  // green
    // Frame 0: every pixel index 1. Frame 1: every pixel index 2.
    CHECK(sprite->tiles[0] == 0x11111111);
    CHECK(sprite->tiles[8] == 0x22222222);

    Diagnostics bad;
    CHECK_FALSE(assets::convertSpriteFile(dir.path() / "walk.png", "assets/walk.png", bad, 8, 16));
    CHECK(bad.format().find("does not divide evenly") != std::string::npos);

    Diagnostics size;
    CHECK_FALSE(assets::convertSpriteFile(dir.path() / "walk.png", "assets/walk.png", size, 12, 8));
    CHECK(size.format().find("not a GBA sprite size") != std::string::npos);
}

TEST_CASE("M2.2: unpackGrid skips empty cells and rejects bad sizes") {
    // 16x8: left opaque, right fully transparent.
    std::vector<std::uint8_t> rgba(16 * 8 * 4, 0);
    for (int y = 0; y < 8; ++y)
        for (int x = 0; x < 8; ++x) {
            rgba[(y * 16 + x) * 4 + 0] = 255;
            rgba[(y * 16 + x) * 4 + 3] = 255;
        }
    assets::Image image{16, 8, rgba};
    Diagnostics diags;
    auto cells = assets::unpackGrid(image, 8, 8, "sheet.png", diags);
    REQUIRE_MESSAGE(cells, diags.format());
    REQUIRE(cells->size() == 1);
    CHECK(cells->at(0).index == 0);
    CHECK(cells->at(0).image.width == 8);

    Diagnostics empty;
    assets::Image blank{8, 8, std::vector<std::uint8_t>(8 * 8 * 4, 0)};
    CHECK_FALSE(assets::unpackGrid(blank, 8, 8, "blank.png", empty));
    CHECK(empty.format().find("every cell is empty") != std::string::npos);
}

TEST_CASE("unpackGrid punches corner background key to transparent") {
    // Magenta sheet; left cell has a red pixel (not at 0,0); right cell is only magenta.
    std::vector<std::uint8_t> rgba(16 * 8 * 4, 0);
    for (size_t i = 0; i < rgba.size(); i += 4) {
        rgba[i] = 255;
        rgba[i + 2] = 255;
        rgba[i + 3] = 255;  // opaque magenta
    }
    rgba[(2 * 16 + 2) * 4 + 0] = 248;
    rgba[(2 * 16 + 2) * 4 + 1] = 0;
    rgba[(2 * 16 + 2) * 4 + 2] = 0;
    rgba[(2 * 16 + 2) * 4 + 3] = 255;

    assets::Image image{16, 8, rgba};
    auto key = assets::detectBackgroundKey(image);
    REQUIRE(key);
    CHECK(key->r == 255);
    CHECK(key->b == 255);

    Diagnostics diags;
    auto cells = assets::unpackGrid(image, 8, 8, "magenta.png", diags);
    REQUIRE_MESSAGE(cells, diags.format());
    REQUIRE(cells->size() == 1);
    CHECK(cells->at(0).index == 0);
    // Magenta pixels in the kept cell are now transparent.
    const auto& out = cells->at(0).image.rgba;
    CHECK(out[3] == 0);  // corner was magenta → alpha 0
    CHECK(out[(2 * 8 + 2) * 4 + 3] == 255);
    CHECK(out[(2 * 8 + 2) * 4 + 0] == 248);
}

TEST_CASE("M3.1 tilemap: 16x16 checker dedupes to 2 tiles and pads map to 32x32") {
    test::TempDir dir;
    // Same layout as samples/tile_bg/assets/bg_checker.png: red|blue / blue|red.
    std::vector<std::uint8_t> rgba(16 * 16 * 4, 255);
    auto fill = [&](int x0, int y0, int x1, int y1, int r, int g, int b) {
        for (int y = y0; y < y1; ++y) {
            for (int x = x0; x < x1; ++x) {
                const size_t i = (static_cast<size_t>(y) * 16 + x) * 4;
                rgba[i] = static_cast<std::uint8_t>(r);
                rgba[i + 1] = static_cast<std::uint8_t>(g);
                rgba[i + 2] = static_cast<std::uint8_t>(b);
            }
        }
    };
    fill(0, 0, 8, 8, 200, 40, 40);
    fill(8, 0, 16, 8, 40, 40, 200);
    fill(0, 8, 8, 16, 40, 40, 200);
    fill(8, 8, 16, 16, 200, 40, 40);
    test::writePng(dir.path() / "check.png", 16, 16, rgba);

    Diagnostics diags;
    auto map = assets::convertTilemapFile(dir.path() / "check.png", "check.png", diags);
    REQUIRE_MESSAGE(map, diags.format());
    CHECK(map->uniqueTileCount() == 2);
    CHECK(map->map.size() == 32 * 32);
    CHECK(map->map[0] == 0);
    CHECK(map->map[1] == 1);
    CHECK(map->map[32] == 1);
    CHECK(map->map[33] == 0);
    CHECK(map->colorCount == 2);
}
