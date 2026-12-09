// player_controller.cpp — the script "PlayerController". YOURS: the engine never changes this file.

#include "player_controller.hpp"

void PlayerController::update(gbe::Object& self) {
    // Move with the D-pad. Solid static walls push the player back out in the
    // engine's physics step right after this script runs.
    if (gbe::input::held(gbe::Key::Left)) self.x -= speed;
    if (gbe::input::held(gbe::Key::Right)) self.x += speed;
    if (gbe::input::held(gbe::Key::Up)) self.y -= speed;
    if (gbe::input::held(gbe::Key::Down)) self.y += speed;
}
