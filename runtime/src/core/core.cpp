#include "gbe/core.hpp"

#include "gbe/hw.hpp"

namespace gbe {

void set_backdrop_color(u16 color) {
    reinterpret_cast<volatile u16*>(hw::kBgPaletteAddress)[0] = color;
}

void configure_video(const VideoConfig& config) {
    u16 value = config.mode & 7;
    if (config.bg0) value |= hw::kDispcntBg0;
    if (config.sprites) {
        // The engine always uses 1D sprite tile mapping: a sprite's tiles are
        // stored one after another, which is how the asset converter writes them.
        value |= hw::kDispcntObj | hw::kDispcntObj1D;
    }
    // Writing without kDispcntForcedBlank also ends the white boot screen.
    hw::dispcnt() = value;
}

void wait_for_vblank() {
    // If we are already inside VBlank (lines 160-227), first wait for it to end;
    // otherwise a fast game loop would run twice in the same VBlank.
    while (hw::vcount() >= hw::kScreenHeight) {
    }
    // Then wait for the next VBlank to begin.
    while (hw::vcount() < hw::kScreenHeight) {
    }
}

}  // namespace gbe
