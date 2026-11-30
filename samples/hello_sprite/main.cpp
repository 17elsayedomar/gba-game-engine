// =============================================================================
// main.cpp — the program's starting point.
//
// SCAFFOLDING: the engine creates this file once, if it is missing. After that
// it belongs to you; the engine never overwrites it. Everything specific to
// your scenes lives in generated/ (rewritten every build) and scripts/ (yours).
// =============================================================================

#include "gen_game.hpp"

#include "gbe/core.hpp"

int main() {
    gen::init();  // start engine modules and load the first scene

    // The game loop. A GBA game never "exits": it runs until the power is off.
    while (true) {
        // Later milestones run input, your scripts, physics and animation here,
        // while the current frame is being drawn.

        gbe::wait_for_vblank();  // the screen finished a frame: safe to update it
        gen::vblank();           // copy the prepared sprite table to the hardware
    }
}
