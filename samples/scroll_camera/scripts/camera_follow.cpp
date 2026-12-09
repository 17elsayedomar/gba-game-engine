// camera_follow.cpp — the script "CameraFollow". YOURS: the engine never changes this file.

#include "camera_follow.hpp"

#include "gbe/camera.hpp"
#include "gbe/input.hpp"

void CameraFollow::update(gbe::Object& self) {
    // `self` is the Player (the robot). Landmark has no script — it only moves
    // on screen because the camera scrolls with you.
    if (gbe::input::held(gbe::Key::Left)) self.x -= speed;
    if (gbe::input::held(gbe::Key::Right)) self.x += speed;
    if (gbe::input::held(gbe::Key::Up)) self.y -= speed;
    if (gbe::input::held(gbe::Key::Down)) self.y += speed;

    // Keep the Player near the center of the 240×160 screen.
    gbe::camera::x = self.x - 112;
    gbe::camera::y = self.y - 72;
}
