#pragma once
// =============================================================================
// gbe/sprites.hpp — hardware sprites ("objects", OBJ).
//
// HOW GBA SPRITES WORK, in three pieces of memory:
//   1. Tiles (sprite VRAM at 0x06010000): the pictures, cut into 8x8-pixel tiles.
//      In 4bpp mode each pixel is a 4-bit number (0-15) pointing into...
//   2. A palette bank (sprite palette at 0x05000200): 16 banks of 16 colors.
//      Pixel value 0 is always transparent. A 4bpp sprite picks ONE bank, so the
//      same tiles shown with the wrong bank get the wrong colors (the "scrambled
//      colors" problem: tiles and palette must come from the same conversion).
//   3. OAM, the sprite table (0x07000000): 128 entries saying, for each sprite,
//      where it is, how big, which tiles and which palette bank.
//
// The display reads OAM while it draws, so we never edit OAM directly. Instead
// the game edits a copy in normal RAM (the "shadow OAM") at any time, and
// commit() copies the whole table to the real OAM during VBlank.
//
// IMPORTANT: an OAM entry filled with zeros is NOT empty. It is a visible 8x8
// sprite at (0, 0) showing tile 0. init() therefore marks all 128 entries as
// hidden; only the sprites the game sets become visible.
// =============================================================================

#include "gbe/types.hpp"

namespace gbe::sprites {

inline constexpr int kCount = 128;  // the hardware has exactly 128 sprite entries

// The hardware supports 12 sprite sizes: a shape and a size number together.
//            size 0   size 1   size 2   size 3
//   Square   8x8      16x16    32x32    64x64
//   Wide     16x8     32x8     32x16    64x32
//   Tall     8x16     8x32     16x32    32x64
enum class Shape : u8 { Square = 0, Wide = 1, Tall = 2 };

struct Sprite {
    s16 x = 0;           // left edge, in screen pixels (-256..255 are usable)
    s16 y = 0;           // top edge, in screen pixels
    u16 tile = 0;        // number of the first 8x8 tile in sprite VRAM (0-1023)
    u8 palette_bank = 0; // which 16-color sprite palette bank (0-15)
    Shape shape = Shape::Square;
    u8 size = 0;         // 0-3, see the table above
    u8 priority = 0;     // 0 = in front of all backgrounds ... 3 = behind them
};

// Hides all 128 sprites, in the shadow table and in real OAM. Call once at startup.
void init();

// Sets one entry of the shadow table. Visible after the next commit().
void set(int index, const Sprite& sprite);

// Moves one entry, keeping its picture and size. Visible after the next commit().
void set_position(int index, int x, int y);

// Changes which tile block an entry shows (for animation). Keeps position/size.
void set_tile(int index, u16 tile);

// Hides one entry. Visible after the next commit().
void hide(int index);

// Copies the shadow table to the real OAM. Call right after wait_for_vblank().
void commit();

// Copies tile graphics into sprite VRAM, starting at tile number `first_tile`.
// Each 8x8 4bpp tile is 8 words (32 bytes).
void load_tiles(u16 first_tile, const u32* words, u32 word_count);

// Copies `count` colors (up to 16) into sprite palette bank `bank`.
void load_palette(u8 bank, const u16* colors, u8 count);

}  // namespace gbe::sprites
