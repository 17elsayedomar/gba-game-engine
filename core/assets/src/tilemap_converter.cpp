#include "gbe/assets/tilemap_converter.hpp"

#include <map>

namespace gbe::assets {
namespace {

std::uint16_t toBgr555(std::uint8_t r, std::uint8_t g, std::uint8_t b) {
    return static_cast<std::uint16_t>((r >> 3) | ((g >> 3) << 5) | ((b >> 3) << 10));
}

}  // namespace

std::optional<ConvertedTilemap> convertTilemap4bpp(const Image& image, const std::string& displayPath,
                                                   Diagnostics& diags) {
    if (image.width <= 0 || image.height <= 0 || image.width % 8 != 0 || image.height % 8 != 0) {
        diags.error(displayPath, "tilemap image size must be positive multiples of 8 (got " +
                                     std::to_string(image.width) + "x" + std::to_string(image.height) + ")");
        return std::nullopt;
    }
    if (image.width > 256 || image.height > 256) {
        diags.error(displayPath, "tilemap image may be at most 256x256 pixels for M3.1 (32x32 map cells)");
        return std::nullopt;
    }

    ConvertedTilemap out;
    out.sourceWidth = image.width;
    out.sourceHeight = image.height;
    out.map.assign(32 * 32, 0);

    // Index the whole image (palette like sprites).
    std::vector<std::uint8_t> indices(static_cast<size_t>(image.width) * image.height, 0);
    std::map<std::uint16_t, int> colorToIndex;
    int next = 1;
    for (int y = 0; y < image.height; ++y) {
        for (int x = 0; x < image.width; ++x) {
            const size_t i = (static_cast<size_t>(y) * image.width + x) * 4;
            if (image.rgba[i + 3] < 128) {
                indices[static_cast<size_t>(y) * image.width + x] = 0;
                continue;
            }
            const std::uint16_t color = toBgr555(image.rgba[i], image.rgba[i + 1], image.rgba[i + 2]);
            auto [it, inserted] = colorToIndex.emplace(color, next);
            if (inserted) {
                if (next > 15) {
                    diags.error(displayPath, "has more than 15 opaque GBA colors (background tiles share one "
                                             "16-color palette)");
                    return std::nullopt;
                }
                out.palette[static_cast<size_t>(next)] = color;
                ++next;
            }
            indices[static_cast<size_t>(y) * image.width + x] = static_cast<std::uint8_t>(it->second);
        }
    }
    out.colorCount = next - 1;

    std::map<std::array<std::uint32_t, 8>, int> tileToIndex;
    const int cellsX = image.width / 8;
    const int cellsY = image.height / 8;
    for (int cy = 0; cy < cellsY; ++cy) {
        for (int cx = 0; cx < cellsX; ++cx) {
            std::array<std::uint32_t, 8> tileWords{};
            for (int row = 0; row < 8; ++row) {
                std::uint32_t word = 0;
                for (int column = 0; column < 8; ++column) {
                    const int px = cx * 8 + column;
                    const int py = cy * 8 + row;
                    const std::uint8_t idx = indices[static_cast<size_t>(py) * image.width + px];
                    word |= static_cast<std::uint32_t>(idx) << (4 * column);
                }
                tileWords[static_cast<size_t>(row)] = word;
            }
            auto [it, inserted] = tileToIndex.emplace(tileWords, static_cast<int>(tileToIndex.size()));
            if (inserted) {
                if (static_cast<int>(tileToIndex.size()) > kMaxBgTiles) {
                    diags.error(displayPath, "needs more than " + std::to_string(kMaxBgTiles) +
                                                 " unique 8x8 tiles (charblock 0 is full)");
                    return std::nullopt;
                }
                for (std::uint32_t w : tileWords) out.tiles.push_back(w);
            }
            out.map[static_cast<size_t>(cy) * 32 + static_cast<size_t>(cx)] =
                static_cast<std::uint16_t>(it->second & 0x3FF);
        }
    }
    return out;
}

std::optional<ConvertedTilemap> convertTilemapFile(const std::filesystem::path& path,
                                                   const std::string& displayPath, Diagnostics& diags) {
    auto image = loadPng(path, displayPath, diags);
    if (!image) return std::nullopt;
    return convertTilemap4bpp(*image, displayPath, diags);
}

Image rasterizeTilemap(const ConvertedTilemap& map, int outW, int outH) {
    Image image;
    image.width = outW;
    image.height = outH;
    image.rgba.assign(static_cast<size_t>(outW) * outH * 4, 0);
    auto put = [&](int x, int y, std::uint16_t bgr, bool opaque) {
        if (x < 0 || y < 0 || x >= outW || y >= outH) return;
        const size_t i = (static_cast<size_t>(y) * outW + x) * 4;
        if (!opaque) {
            image.rgba[i + 3] = 0;
            return;
        }
        const int r = (bgr & 31) * 8;
        const int g = ((bgr >> 5) & 31) * 8;
        const int b = ((bgr >> 10) & 31) * 8;
        image.rgba[i] = static_cast<std::uint8_t>(r);
        image.rgba[i + 1] = static_cast<std::uint8_t>(g);
        image.rgba[i + 2] = static_cast<std::uint8_t>(b);
        image.rgba[i + 3] = 255;
    };
    for (int cy = 0; cy * 8 < outH; ++cy) {
        for (int cx = 0; cx * 8 < outW; ++cx) {
            const int mapIndex = cy * 32 + cx;
            if (mapIndex < 0 || mapIndex >= static_cast<int>(map.map.size())) continue;
            const int tile = map.map[static_cast<size_t>(mapIndex)] & 0x3FF;
            if (tile < 0 || tile >= map.uniqueTileCount()) continue;
            const std::uint32_t* words = map.tiles.data() + static_cast<size_t>(tile) * 8;
            for (int row = 0; row < 8; ++row) {
                const std::uint32_t word = words[row];
                for (int col = 0; col < 8; ++col) {
                    const int idx = static_cast<int>((word >> (4 * col)) & 0xF);
                    put(cx * 8 + col, cy * 8 + row, map.palette[static_cast<size_t>(idx)], idx != 0);
                }
            }
        }
    }
    return image;
}

}  // namespace gbe::assets
