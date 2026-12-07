#include "gbe/assets/sprite_converter.hpp"

#include <cstring>

#include "gbe/common/files.hpp"

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace gbe::assets {
namespace {

// Packs one frame's pixels (already indexed) into 8x8 tile words in reading order.
void appendFrameTiles(ConvertedSprite& sprite, const std::vector<std::uint8_t>& indices, int imageWidth,
                      int originX, int originY, int frameWidth, int frameHeight) {
    for (int tileY = 0; tileY < frameHeight; tileY += 8) {
        for (int tileX = 0; tileX < frameWidth; tileX += 8) {
            for (int row = 0; row < 8; ++row) {
                std::uint32_t word = 0;
                for (int column = 0; column < 8; ++column) {
                    const int x = originX + tileX + column;
                    const int y = originY + tileY + row;
                    const size_t pixel = static_cast<size_t>(y) * static_cast<size_t>(imageWidth) + static_cast<size_t>(x);
                    word |= static_cast<std::uint32_t>(indices[pixel]) << (4 * column);
                }
                sprite.tiles.push_back(word);
            }
        }
    }
}

}  // namespace

std::optional<Image> loadPng(const std::filesystem::path& path, const std::string& displayPath, Diagnostics& diags) {
    std::string error;
    auto bytes = readFile(path, error);
    if (!bytes) {
        diags.error(displayPath, error);
        return std::nullopt;
    }
    static constexpr unsigned char kSignature[8] = {0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (bytes->size() < 8 || std::memcmp(bytes->data(), kSignature, 8) != 0) {
        diags.error(displayPath, "is not a PNG file (only PNG images can be imported)");
        return std::nullopt;
    }

    int width = 0, height = 0, channels = 0;
    stbi_uc* pixels = stbi_load_from_memory(reinterpret_cast<const stbi_uc*>(bytes->data()),
                                            static_cast<int>(bytes->size()), &width, &height, &channels, 4);
    if (!pixels) {
        diags.error(displayPath, std::string("could not decode the PNG: ") + stbi_failure_reason());
        return std::nullopt;
    }
    Image image;
    image.width = width;
    image.height = height;
    image.rgba.assign(pixels, pixels + static_cast<size_t>(width) * height * 4);
    stbi_image_free(pixels);
    return image;
}

std::optional<ObjSize> objSizeFor(int width, int height) {
    // [shape][size] -> width x height, from the hardware's table.
    static constexpr int kSizes[3][4][2] = {
        {{8, 8}, {16, 16}, {32, 32}, {64, 64}},  // square
        {{16, 8}, {32, 8}, {32, 16}, {64, 32}},  // wide
        {{8, 16}, {8, 32}, {16, 32}, {32, 64}},  // tall
    };
    for (int shape = 0; shape < 3; ++shape) {
        for (int size = 0; size < 4; ++size) {
            if (kSizes[shape][size][0] == width && kSizes[shape][size][1] == height) return ObjSize{shape, size};
        }
    }
    return std::nullopt;
}

std::optional<ConvertedSprite> convertSprite4bpp(const Image& image, const std::string& displayPath,
                                                 Diagnostics& diags, int frameWidth, int frameHeight) {
    if ((frameWidth == 0) != (frameHeight == 0)) {
        diags.error(displayPath, "set both frame width and height for a sprite sheet, or leave both 0 for "
                                 "a single-frame sprite");
        return std::nullopt;
    }
    if (frameWidth < 0 || frameHeight < 0) {
        diags.error(displayPath, "frame width and height must be positive");
        return std::nullopt;
    }

    const int cellW = frameWidth > 0 ? frameWidth : image.width;
    const int cellH = frameHeight > 0 ? frameHeight : image.height;

    auto objSize = objSizeFor(cellW, cellH);
    if (!objSize) {
        const std::string what = frameWidth > 0 ? "frame size " : "";
        diags.error(displayPath, what + std::to_string(cellW) + "x" + std::to_string(cellH) +
                                     " pixels is not a GBA sprite size. Use one of: 8x8, 16x16, 32x32, 64x64, "
                                     "16x8, 32x8, 32x16, 64x32, 8x16, 8x32, 16x32, 32x64");
        return std::nullopt;
    }

    if (image.width % cellW != 0 || image.height % cellH != 0) {
        diags.error(displayPath, std::to_string(image.width) + "x" + std::to_string(image.height) +
                                     " pixels does not divide evenly into " + std::to_string(cellW) + "x" +
                                     std::to_string(cellH) + " frames (the sheet width and height must be "
                                     "multiples of the frame size)");
        return std::nullopt;
    }

    const int columns = image.width / cellW;
    const int rows = image.height / cellH;
    const int frameCount = columns * rows;

    ConvertedSprite sprite;
    sprite.width = cellW;
    sprite.height = cellH;
    sprite.frameCount = frameCount;
    sprite.objSize = *objSize;

    // Rules 1-3: one shared palette for the whole sheet (or the single frame).
    std::vector<std::uint8_t> indices(static_cast<size_t>(image.width) * static_cast<size_t>(image.height), 0);
    std::vector<std::uint16_t> colors;  // distinct GBA colors in order of first appearance
    for (size_t i = 0; i < indices.size(); ++i) {
        const std::uint8_t* p = &image.rgba[i * 4];
        if (p[3] < 128) continue;  // transparent
        auto color = static_cast<std::uint16_t>((p[0] >> 3) | ((p[1] >> 3) << 5) | ((p[2] >> 3) << 10));
        size_t index = 0;
        while (index < colors.size() && colors[index] != color) ++index;
        if (index == colors.size()) colors.push_back(color);
        if (index < 15) indices[i] = static_cast<std::uint8_t>(index + 1);
    }
    if (colors.size() > 15) {
        diags.error(displayPath, "uses " + std::to_string(colors.size()) +
                                     " colors, but a 16-color (4bpp) sprite can have at most 15 colors plus "
                                     "transparent. Reduce the colors in your image editor. (Colors are counted "
                                     "after reducing each channel to the GBA's 32 levels.)");
        return std::nullopt;
    }
    sprite.colorCount = static_cast<int>(colors.size());
    for (size_t i = 0; i < colors.size(); ++i) sprite.palette[i + 1] = colors[i];

    // Rules 4-5 per frame, row-major.
    sprite.tiles.reserve(static_cast<size_t>(frameCount) * static_cast<size_t>(sprite.tilesPerFrame()) * 8);
    for (int row = 0; row < rows; ++row) {
        for (int column = 0; column < columns; ++column) {
            appendFrameTiles(sprite, indices, image.width, column * cellW, row * cellH, cellW, cellH);
        }
    }
    return sprite;
}

Image toImage(const ConvertedSprite& sprite, int frame) {
    Image image;
    if (frame < 0 || frame >= sprite.frameCount || sprite.width <= 0 || sprite.height <= 0) return image;
    image.width = sprite.width;
    image.height = sprite.height;
    image.rgba.assign(static_cast<size_t>(sprite.width) * static_cast<size_t>(sprite.height) * 4, 0);
    const int tilesPerRow = sprite.width / 8;
    const size_t frameTileBase = static_cast<size_t>(frame) * static_cast<size_t>(sprite.tilesPerFrame());
    // 5 bits -> 8 bits: repeat the top bits in the bottom, so 31 becomes 255
    // (not 248) and black stays 0.
    auto expand = [](int c5) { return static_cast<std::uint8_t>((c5 << 3) | (c5 >> 2)); };
    for (int y = 0; y < sprite.height; ++y) {
        for (int x = 0; x < sprite.width; ++x) {
            const size_t tile = frameTileBase + static_cast<size_t>((y / 8) * tilesPerRow + x / 8);
            const std::uint32_t row = sprite.tiles[tile * 8 + static_cast<size_t>(y % 8)];
            const int index = static_cast<int>((row >> ((x % 8) * 4)) & 0xF);
            if (index == 0) continue;  // transparent
            const std::uint16_t color = sprite.palette[static_cast<size_t>(index)];
            std::uint8_t* px = &image.rgba[(static_cast<size_t>(y) * static_cast<size_t>(sprite.width) +
                                            static_cast<size_t>(x)) * 4];
            px[0] = expand(color & 31);
            px[1] = expand((color >> 5) & 31);
            px[2] = expand((color >> 10) & 31);
            px[3] = 255;
        }
    }
    return image;
}

std::optional<ConvertedSprite> convertSpriteFile(const std::filesystem::path& path, const std::string& displayPath,
                                                 Diagnostics& diags, int frameWidth, int frameHeight) {
    auto image = loadPng(path, displayPath, diags);
    if (!image) return std::nullopt;
    return convertSprite4bpp(*image, displayPath, diags, frameWidth, frameHeight);
}

}  // namespace gbe::assets
