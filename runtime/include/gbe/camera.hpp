#pragma once
// =============================================================================
// gbe/camera.hpp — which part of the world the 240×160 screen is looking at.
//
// Object x/y are WORLD positions (where things really are). The camera is the
// top-left corner of the window. Each frame, place_sprites() writes
//   screen = world − camera
// into OAM. Analogy: the GBA screen is a cardboard cutout; moving the camera
// slides the paper (the world) underneath it.
//
// Scripts may assign gbe::camera::x / y (usually after moving the player).
// Call reset() when loading a scene if you want (0, 0) every time.
// =============================================================================

#include "gbe/fixed.hpp"

namespace gbe::camera {

inline fixed x{};
inline fixed y{};

inline void reset() {
    x = fixed{};
    y = fixed{};
}

}  // namespace gbe::camera
