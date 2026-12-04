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
inline constexpr u32 kObjTilesAddress = 0x0601'0000;    // sprite tile graphics (32 KB in modes 0-2)
inline constexpr u32 kOamAddress = 0x0700'0000;         // OAM: the table of 128 sprites

// --- Registers ---------------------------------------------------------------
inline volatile u16& reg16(u32 address) { return *reinterpret_cast<volatile u16*>(address); }

// DISPCNT (display control): video mode and which layers are switched on.
inline volatile u16& dispcnt() { return reg16(0x0400'0000); }
// VCOUNT: the screen line being drawn right now (0-159 visible, 160-227 VBlank).
inline volatile u16& vcount() { return reg16(0x0400'0006); }
// KEYINPUT: one bit per button, 0 while the button is down (see input.hpp).
inline volatile u16& keyinput() { return reg16(0x0400'0130); }

// DISPCNT bits.
inline constexpr u16 kDispcntForcedBlank = 1 << 7;  // screen shows white; VRAM can be written freely
inline constexpr u16 kDispcntObj1D = 1 << 6;        // sprite tiles stored one after another (see sprites.hpp)
inline constexpr u16 kDispcntBg0 = 1 << 8;
inline constexpr u16 kDispcntObj = 1 << 12;         // show sprites

inline constexpr int kScreenWidth = 240;
inline constexpr int kScreenHeight = 160;

}  // namespace gbe::hw
