// player_controller.cpp — the script "PlayerController". YOURS: the engine never changes this file.

#include "player_controller.hpp"

void PlayerController::update(gbe::Object& self) {
    // Move with the D-pad. held() is true in every frame the button is down,
    // so the object keeps moving while you hold it.
    if (gbe::input::held(gbe::Key::Left)) self.x -= speed;
    if (gbe::input::held(gbe::Key::Right)) self.x += speed;
    if (gbe::input::held(gbe::Key::Up)) self.y -= speed;
    if (gbe::input::held(gbe::Key::Down)) self.y += speed;
}
