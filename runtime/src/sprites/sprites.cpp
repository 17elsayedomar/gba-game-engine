#include "gbe/sprites.hpp"

#include "gbe/hw.hpp"

namespace gbe::sprites {
namespace {

// One OAM entry as the hardware stores it: three 16-bit "attributes" plus a
// fourth value that belongs to the rotation/scaling tables (unused here).
struct alignas(4) OamEntry {
    u16 attr0;  // bits 0-7 Y, bit 9 "hide", bits 14-15 shape
    u16 attr1;  // bits 0-8 X, bits 14-15 size
    u16 attr2;  // bits 0-9 tile, bits 10-11 priority, bits 12-15 palette bank
    u16 fill;   // rotation/scaling data; left as 0
};
static_assert(sizeof(OamEntry) == 8, "an OAM entry is exactly 8 bytes");

constexpr u16 kAttr0Hide = 1 << 9;

OamEntry shadow[kCount];  // the copy in normal RAM that the game edits

}  // namespace

void init() {
    for (int i = 0; i < kCount; ++i) shadow[i] = OamEntry{kAttr0Hide, 0, 0, 0};
    commit();
}

void set(int index, const Sprite& s) {
    if (index < 0 || index >= kCount) return;
    // Y is stored in 8 bits and X in 9 bits; values wrap around, so y = -8 is
    // stored as 248, which the hardware draws partly above the top edge.
    shadow[index].attr0 = static_cast<u16>((s.y & 0xFF) | (static_cast<u16>(s.shape) << 14));
    shadow[index].attr1 = static_cast<u16>((s.x & 0x1FF) | ((s.size & 3) << 14));
    shadow[index].attr2 =
        static_cast<u16>((s.tile & 0x3FF) | ((s.priority & 3) << 10) | ((s.palette_bank & 15) << 12));
}

void set_position(int index, int x, int y) {
    if (index < 0 || index >= kCount) return;
    // Replace only the position bits; shape, size, "hide" and the tile stay.
    shadow[index].attr0 = static_cast<u16>((shadow[index].attr0 & ~0xFF) | (y & 0xFF));
    shadow[index].attr1 = static_cast<u16>((shadow[index].attr1 & ~0x1FF) | (x & 0x1FF));
}

void set_tile(int index, u16 tile) {
    if (index < 0 || index >= kCount) return;
    // Attr2 bits 0-9 = tile; keep priority and palette bank.
    shadow[index].attr2 = static_cast<u16>((shadow[index].attr2 & ~0x3FF) | (tile & 0x3FF));
}

void hide(int index) {
    if (index < 0 || index >= kCount) return;
    shadow[index].attr0 = kAttr0Hide;
}

void commit() {
    // OAM may only be written 16 or 32 bits at a time (8-bit writes are ignored),
    // so copy in 32-bit words: 128 entries x 8 bytes = 256 words.
    const u32* from = reinterpret_cast<const u32*>(shadow);
    volatile u32* to = reinterpret_cast<volatile u32*>(hw::kOamAddress);
    for (int i = 0; i < kCount * 2; ++i) to[i] = from[i];
}

void load_tiles(u16 first_tile, const u32* words, u32 word_count) {
    volatile u32* to = reinterpret_cast<volatile u32*>(hw::kObjTilesAddress) + first_tile * 8;
    for (u32 i = 0; i < word_count; ++i) to[i] = words[i];
}

void load_palette(u8 bank, const u16* colors, u8 count) {
    volatile u16* to = reinterpret_cast<volatile u16*>(hw::kObjPaletteAddress) + (bank & 15) * 16;
    for (u8 i = 0; i < count && i < 16; ++i) to[i] = colors[i];
}

}  // namespace gbe::sprites
