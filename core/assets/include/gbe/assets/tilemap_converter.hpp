#pragma once
// =============================================================================
// Tilemap converter (M3.1): PNG → unique 8×8 4bpp BG tiles + a map of indexes.
//
// The image width and height must be multiples of 8. The map is padded to
// 32×32 (GBA regular BG size we use). Identical 8×8 cells share one tile
// (dedupe). Palette rules match sprites: ≤15 opaque GBA colors + index 0.
// =============================================================================

#include <array>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

#include "gbe/assets/sprite_converter.hpp"
#include "gbe/common/diagnostics.hpp"

namespace gbe::assets {

struct ConvertedTilemap {
    int sourceWidth = 0;   // pixels of the PNG (before pad)
    int sourceHeight = 0;
    int mapWidth = 32;     // always 32 for M3.1 screenblock
    int mapHeight = 32;
    int colorCount = 0;
    std::array<std::uint16_t, 16> palette{};
    std::vector<std::uint32_t> tiles;   // uniqueTileCount * 8 words
    std::vector<std::uint16_t> map;     // 32*32 screen entries (tile index in bits 0-9)

    int uniqueTileCount() const { return static_cast<int>(tiles.size() / 8); }
};

// Max unique 4bpp tiles that fit in charblock 0 (16 KiB / 32 bytes).
inline constexpr int kMaxBgTiles = 512;

std::optional<ConvertedTilemap> convertTilemap4bpp(const Image& image, const std::string& displayPath,
                                                   Diagnostics& diags);

std::optional<ConvertedTilemap> convertTilemapFile(const std::filesystem::path& path,
                                                   const std::string& displayPath, Diagnostics& diags);

// Paints the top-left outW×outH pixels of the map (8×8 cells) for editor preview.
Image rasterizeTilemap(const ConvertedTilemap& map, int outW = 240, int outH = 160);

}  // namespace gbe::assets
