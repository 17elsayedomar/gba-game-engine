#pragma once
// =============================================================================
// camera_follow.hpp — the script "CameraFollow".
//
// YOURS: the engine created this file once and never changes it again.
// Moves the object with the D-pad, then aims the camera so the object stays
// near the middle of the 240×160 screen (world − camera = on-screen place).
// =============================================================================

#include "gbe/script.hpp"

struct CameraFollow {
    GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame while a direction is held")

    void update(gbe::Object& self);
};
