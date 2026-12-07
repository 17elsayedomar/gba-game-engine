#pragma once
// =============================================================================
// Sprite converter: PNG image -> GBA 4bpp tiles + 16-color palette.
//
// Rules (the same as tools/png_to_gba_reference.py, checked in a ROM in M1.1):
//   1. Pixels with alpha < 128 are transparent and get palette index 0.
//   2. Every other color is reduced to the GBA's 5 bits per channel (value >> 3)
//      and packed as BGR555. Two PNG colors that only differ in the lowest 3 bits
//      become the same GBA color.
//   3. Indices 1-15 are given out in order of first appearance, reading the image
//      row by row from the top-left. More than 15 colors is an error.
//   4. The image is cut into 8x8 tiles in reading order (what the GBA's "1D"
//      sprite tile mapping expects for one sprite).
//   5. Each tile row of 8 pixels becomes one 32-bit word; the leftmost pixel is
//      the lowest 4 bits.
//
// Sprite sheets (M2.2): pass frameWidth/frameHeight to cut the PNG into equal
// cells. The palette is shared across the whole sheet. Frames are stored one
// after another in row-major order (left to right, top to bottom). width/height
// on ConvertedSprite are always the size of one frame (one GBA OBJ).
// =============================================================================

#include <array>
#include <cstdint>
#include <filesystem>
#include <optional>
#include <string>
#include <vector>

#include "gbe/common/diagnostics.hpp"

namespace gbe::assets {

struct Image {
    int width = 0;
    int height = 0;
    std::vector<std::uint8_t> rgba;  // 4 bytes per pixel, rows from the top
};

// Reads a PNG file (any PNG color type and bit depth). `displayPath` is used in
// messages. Only PNG is accepted, so every project uses lossless images.
std::optional<Image> loadPng(const std::filesystem::path& path, const std::string& displayPath, Diagnostics& diags);

// The hardware's sprite sizes. shape: 0 square, 1 wide, 2 tall; size: 0-3.
struct ObjSize {
    int shape = 0;
    int size = 0;
};
std::optional<ObjSize> objSizeFor(int width, int height);

struct ConvertedSprite {
    int width = 0;   // one frame (GBA OBJ size)
    int height = 0;
    int frameCount = 1;
    int colorCount = 0;                     // colors besides transparent (0-15)
    std::array<std::uint16_t, 16> palette{};  // BGR555; entry 0 unused (transparent)
    std::vector<std::uint32_t> tiles;       // frameCount * tilesPerFrame() * 8 words
    ObjSize objSize;

    int tilesPerFrame() const { return (width / 8) * (height / 8); }
    int tileCount() const { return static_cast<int>(tiles.size() / 8); }
};

// Converts one image into 4bpp sprite tile data. frameWidth/frameHeight both 0
// (or equal to the image size) = one frame. Both positive = a sheet of that cell
// size; the image must divide evenly and each cell must be a legal GBA size.
std::optional<ConvertedSprite> convertSprite4bpp(const Image& image, const std::string& displayPath,
                                                 Diagnostics& diags, int frameWidth = 0, int frameHeight = 0);

// Decodes one frame's tiles and palette back into an image, exactly as the GBA
// will show that frame (5-bit colors stretched to 8 bits; index 0 transparent).
// `frame` out of range returns an empty (0x0) image. The editor uses this so its
// viewport shows the game's real colors.
Image toImage(const ConvertedSprite& sprite, int frame = 0);

// loadPng + convertSprite4bpp.
std::optional<ConvertedSprite> convertSpriteFile(const std::filesystem::path& path, const std::string& displayPath,
                                                 Diagnostics& diags, int frameWidth = 0, int frameHeight = 0);

}  // namespace gbe::assets
