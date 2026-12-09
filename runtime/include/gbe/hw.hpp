#pragma once
// =============================================================================
// gbe/hw.hpp — where the GBA hardware lives in memory.
//
// The GBA has no "graphics API". The picture is controlled by writing numbers
// to fixed memory addresses: some are *registers* (settings such as "which video
// mode"), others are memory areas the screen hardware reads directly (palettes,
// tile graphics, the sprite table). This header names the ones the runtime uses.
//
// `volatile` tells the compiler: "this memory can change, or be read, by
// something other than this program (the display hardware), so never skip or
// reorder these reads and writes". Without it, a loop waiting for the screen
// could be optimized away.
//
// Reference: GBATEK (problemkaputt.de/gbatek.htm) and Tonc (coranac.com/tonc).
// =============================================================================

#include "gbe/types.hpp"

namespace gbe::hw {

// --- Memory areas ------------------------------------------------------------
inline constexpr u32 kBgPaletteAddress = 0x0500'0000;   // 256 colors for backgrounds
inline constexpr u32 kObjPaletteAddress = 0x0500'0200;  // 256 colors for sprites ("objects")
inline constexpr u32 kBgVramAddress = 0x0600'0000;      // BG tiles + maps (64 KB in modes 0-2)
inline constexpr u32 kObjTilesAddress = 0x0601'0000;    // sprite tile graphics (32 KB in modes 0-2)
inline constexpr u32 kOamAddress = 0x0700'0000;         // OAM: the table of 128 sprites

// One charblock = 16 KB of tile graphics. Screenblocks are 2 KB map chunks.
inline constexpr u32 kCharblockBytes = 16 * 1024;
inline constexpr u32 kScreenblockBytes = 2 * 1024;

// --- Registers ---------------------------------------------------------------
inline volatile u16& reg16(u32 address) { return *reinterpret_cast<volatile u16*>(address); }

// DISPCNT (display control): video mode and which layers are switched on.
inline volatile u16& dispcnt() { return reg16(0x0400'0000); }
// BG0CNT: size, charbase, screenbase, 4bpp/8bpp for background 0.
inline volatile u16& bg0cnt() { return reg16(0x0400'0008); }
inline volatile u16& bg0hofs() { return reg16(0x0400'0010); }
inline volatile u16& bg0vofs() { return reg16(0x0400'0012); }
// VCOUNT: the screen line being drawn right now (0-159 visible, 160-227 VBlank).
inline volatile u16& vcount() { return reg16(0x0400'0006); }
// KEYINPUT: one bit per button, 0 while the button is down (see input.hpp).
inline volatile u16& keyinput() { return reg16(0x0400'0130); }

// DISPCNT bits.
inline constexpr u16 kDispcntForcedBlank = 1 << 7;  // screen shows white; VRAM can be written freely
inline constexpr u16 kDispcntObj1D = 1 << 6;        // sprite tiles stored one after another (see sprites.hpp)
inline constexpr u16 kDispcntBg0 = 1 << 8;
inline constexpr u16 kDispcntObj = 1 << 12;         // show sprites

// BG0CNT bits used by M3.1 (regular 4bpp, 256×256, charblock 0, screenblock 28).
// Priority bits 0-1: 0 = in front … 3 = furthest back. Wallpaper stays at 3 so
// sprites (default priority 1) draw on top; equal priority still favors OBJ.
inline constexpr u16 kBg0cntPriority = 3;
inline constexpr u16 kBg0cnt4bpp = 0;               // bit 7 clear = 16-color tiles
inline constexpr u16 kBg0cntSize256 = 0;            // bits 14-15 = 0 → 256×256
inline constexpr int kBg0Charblock = 0;
inline constexpr int kBg0Screenblock = 28;
inline constexpr u16 kBg0cntM31 = static_cast<u16>(
    kBg0cntPriority | (kBg0Charblock << 2) | (kBg0Screenblock << 8) | kBg0cnt4bpp | kBg0cntSize256);

inline constexpr int kScreenWidth = 240;
inline constexpr int kScreenHeight = 160;

}  // namespace gbe::hw
