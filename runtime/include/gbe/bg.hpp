#pragma once
// =============================================================================
// gbe/bg.hpp — Mode 0 regular background 0 (tilemap wallpaper under sprites).
//
// M3.1 layout (fixed):
//   - Charblock 0: 4bpp 8×8 BG tiles
//   - Screenblock 28: 32×32 map entries (256×256 px world; screen shows 240×160)
//   - BG palette colors 0-15 (color 0 is also the backdrop if you set it there)
//
// Analogy: sprites are stickers; BG0 is wrapping paper stamped from a sheet of
// 8×8 stamps. The map says which stamp goes in each cell.
// =============================================================================

#include "gbe/types.hpp"

namespace gbe::bg {

inline constexpr int kMapWidth = 32;
inline constexpr int kMapHeight = 32;
inline constexpr int kMapEntries = kMapWidth * kMapHeight;  // 1024
inline constexpr int kTileBytes = 32;  // one 8×8 4bpp tile
inline constexpr int kTileWords = kTileBytes / 4;

// Writes BG0CNT (priority 3 = behind sprites) and resets scroll to (0, 0).
// Call during load, before configure_video turns the picture on. Does not set
// DISPCNT (that is configure_video's job via VideoConfig::bg0).
void setup_bg0();

// Copy 4bpp tile words into charblock 0, starting at tile index `first_tile`
// (each tile is 8 words). Same packing as sprite tiles.
void load_tiles(u16 first_tile, const u32* words, u32 word_count);

// Copy up to 16 colors into BG palette bank 0 (addresses 0-15).
void load_palette(const u16* colors, u8 count);

// Copy a full 32×32 screenblock of map entries (tile index in bits 0-9).
void load_map(const u16* entries);

}  // namespace gbe::bg
