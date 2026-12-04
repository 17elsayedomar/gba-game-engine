#pragma once
// =============================================================================
// gbe/input.hpp — the GBA's ten buttons.
//
// HOW THE HARDWARE REPORTS BUTTONS: the register KEYINPUT (0x04000130) has one
// bit per button, and a bit is 0 while its button is DOWN (1 = up). That is
// "active low", a common electronics convention; it trips up many beginners.
//
// The engine reads the register once per frame, at the start of gen::update(),
// and keeps this frame's and last frame's buttons. Everything in the frame
// (all scripts) then sees the same buttons, even if the player presses one
// halfway through: the game stays deterministic (D-008).
//
//   held(key)      the button is down this frame        (walk while held)
//   pressed(key)   down this frame, up the frame before  (jump once per press)
//   released(key)  up this frame, down the frame before
//
// update() takes the raw register value as an argument instead of reading the
// hardware itself. That keeps this module testable on a PC, and lets emulator
// tests hand it chosen buttons (tests/emulator).
// =============================================================================

#include "gbe/types.hpp"

namespace gbe {

// The bit of each button in KEYINPUT.
enum class Key : u16 {
    A = 1 << 0,
    B = 1 << 1,
    Select = 1 << 2,
    Start = 1 << 3,
    Right = 1 << 4,
    Left = 1 << 5,
    Up = 1 << 6,
    Down = 1 << 7,
    R = 1 << 8,
    L = 1 << 9,
};

namespace input {

inline constexpr u16 kAllKeys = 0x03FF;  // the ten button bits

// Call once per frame with the value of KEYINPUT (gbe::hw::keyinput()).
void update(u16 keyinput);

bool held(Key key);
bool pressed(Key key);
bool released(Key key);

}  // namespace input
}  // namespace gbe
