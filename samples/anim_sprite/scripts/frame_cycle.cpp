// frame_cycle.cpp — the script "FrameCycle". YOURS: the engine never changes this file.

#include "frame_cycle.hpp"

void FrameCycle::update(gbe::Object& self) {
    if (hold < 1) return;
    ++tick_;
    if (tick_ < hold) return;
    tick_ = 0;
    // Flip between the two pictures of this sample's sheet. Assigning `frame`
    // directly is fine; place_sprites() calls tile_index() afterwards.
    self.frame = static_cast<gbe::u16>(self.frame == 0 ? 1 : 0);
}
