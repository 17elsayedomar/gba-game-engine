#pragma once
// =============================================================================
// gbe/core.hpp — the smallest pieces every game needs: colors, turning the
// display on, and waiting for the right moment to update the screen.
// =============================================================================

#include "gbe/types.hpp"

namespace gbe {

// A GBA color: 5 bits each of red, green and blue (0-31), packed as
// 0bbbbbgggggrrrrr ("BGR555"). 32 x 32 x 32 = 32,768 possible colors.
constexpr u16 rgb15(u8 red, u8 green, u8 blue) {
    return static_cast<u16>((red & 31) | ((green & 31) << 5) | ((blue & 31) << 10));
}

// The color shown wherever nothing else is drawn (palette entry 0 of the
// background palette, called the "backdrop").
void set_backdrop_color(u16 color);

// What the display should show. More layers and modes arrive in later milestones.
struct VideoConfig {
    u8 mode = 0;           // video mode 0-5; mode 0 = four tile backgrounds + sprites
    bool sprites = false;  // show the sprite layer
    bool bg0 = false;      // show regular background 0 (tilemap; see gbe/bg.hpp)
};

// Applies a VideoConfig and takes the screen out of "forced blank" (the white
// screen the GBA shows right after the boot logo). Load graphics BEFORE calling
// this, so the first visible frame is already complete.
void configure_video(const VideoConfig& config);

// Waits until the screen has finished drawing the current frame ("VBlank", the
// vertical blanking period). VBlank is the safe time to change what is on screen:
// changing sprites while a frame is being drawn could show half-old, half-new
// pictures ("tearing"). A frame takes 1/59.73 of a second, so a game that calls
// this once per loop runs at about 60 frames per second.
//
// LIMITATION (M1.1): this "busy-waits" (keeps the CPU checking VCOUNT), which
// wastes battery. A later milestone switches to a VBlank interrupt + the BIOS
// call VBlankIntrWait, which lets the CPU sleep.
void wait_for_vblank();

}  // namespace gbe
