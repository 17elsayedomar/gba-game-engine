#pragma once
// =============================================================================
// player_controller.hpp — the script "PlayerController".
//
// YOURS: the engine created this file once and never changes it again.
// Attach the script to an object in the editor: Inspector > Add Component >
// Script > PlayerController.
//
// Values marked with GBE_PROPERTY appear in the Inspector, where you can set
// them per object; the value written here is the default.
//     GBE_PROPERTY(type, name, "default", "help text shown in the editor")
//     types so far: gbe::fixed (a number with a fraction), int, bool
// Write each GBE_PROPERTY on one line. More in gbe/script.hpp.
// =============================================================================

#include "gbe/script.hpp"

struct PlayerController {
    GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame while a direction is held")

    // Called once per frame, before the screen shows the next picture. `self`
    // is the object this script is attached to: self.x and self.y are its
    // position in pixels (gbe::fixed, so 1.5 is one and a half pixels).
    void update(gbe::Object& self);
};
