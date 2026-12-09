#include "gbe/bg.hpp"

#include "gbe/hw.hpp"

namespace gbe::bg {

void setup_bg0() {
    hw::bg0cnt() = hw::kBg0cntM31;
    hw::bg0hofs() = 0;
    hw::bg0vofs() = 0;
}

void load_tiles(u16 first_tile, const u32* words, u32 word_count) {
    // Charblock 0 starts at BG VRAM. One 4bpp tile = 8 words of 32 bits.
    volatile u32* to =
        reinterpret_cast<volatile u32*>(hw::kBgVramAddress + hw::kBg0Charblock * hw::kCharblockBytes) +
        first_tile * kTileWords;
    for (u32 i = 0; i < word_count; ++i) to[i] = words[i];
}

void load_palette(const u16* colors, u8 count) {
    volatile u16* to = reinterpret_cast<volatile u16*>(hw::kBgPaletteAddress);
    for (u8 i = 0; i < count && i < 16; ++i) to[i] = colors[i];
}

void load_map(const u16* entries) {
    volatile u16* to = reinterpret_cast<volatile u16*>(hw::kBgVramAddress +
                                                      hw::kBg0Screenblock * hw::kScreenblockBytes);
    for (int i = 0; i < kMapEntries; ++i) to[i] = entries[i];
}

}  // namespace gbe::bg
