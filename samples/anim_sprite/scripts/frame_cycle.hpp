#pragma once
// =============================================================================
// frame_cycle.hpp — the script "FrameCycle".
//
// YOURS: the engine created this file once and never changes it again.
// Advances the object's sprite sheet one picture at a time so you can see
// animation in mGBA. Attach it in the editor: Inspector > Add Component >
// Script > FrameCycle.
// =============================================================================

#include "gbe/script.hpp"

struct FrameCycle {
    GBE_PROPERTY(int, hold, "4", "How many frames to wait before showing the next picture")

    // Called once per frame. `self.set_frame` picks which cell of the sheet to
    // show; place_sprites() then updates the OAM tile.
    void update(gbe::Object& self);

private:
    int tick_ = 0;  // counts frames since the last picture change (not in the Inspector)
};
