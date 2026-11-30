#include "gbe/assets/sprite_converter.hpp"

#include <cstring>

#include "gbe/common/files.hpp"

#define STBI_ONLY_PNG
#define STBI_NO_STDIO
#include "stb_image.h"

namespace gbe::assets {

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
                                                 Diagnostics& diags) {
    auto objSize = objSizeFor(image.width, image.height);
    if (!objSize) {
        diags.error(displayPath, std::to_string(image.width) + "x" + std::to_string(image.height) +
                                     " pixels is not a GBA sprite size. Use one of: 8x8, 16x16, 32x32, 64x64, "
                                     "16x8, 32x8, 32x16, 64x32, 8x16, 8x32, 16x32, 32x64");
        return std::nullopt;
    }

    ConvertedSprite sprite;
    sprite.width = image.width;
    sprite.height = image.height;
    sprite.objSize = *objSize;

    // Rules 1-3: one palette index per pixel.
    std::vector<std::uint8_t> indices(static_cast<size_t>(image.width) * image.height, 0);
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

    // Rules 4-5: tiles in reading order, one word per tile row.
    for (int tileY = 0; tileY < image.height; tileY += 8) {
        for (int tileX = 0; tileX < image.width; tileX += 8) {
            for (int row = 0; row < 8; ++row) {
                std::uint32_t word = 0;
                for (int column = 0; column < 8; ++column) {
                    size_t pixel = static_cast<size_t>(tileY + row) * image.width + tileX + column;
                    word |= static_cast<std::uint32_t>(indices[pixel]) << (4 * column);
                }
                sprite.tiles.push_back(word);
            }
        }
    }
    return sprite;
}

std::optional<ConvertedSprite> convertSpriteFile(const std::filesystem::path& path, const std::string& displayPath,
                                                 Diagnostics& diags) {
    auto image = loadPng(path, displayPath, diags);
    if (!image) return std::nullopt;
    return convertSprite4bpp(*image, displayPath, diags);
}

}  // namespace gbe::assets
