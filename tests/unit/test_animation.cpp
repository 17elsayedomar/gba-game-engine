// M3.2: SpriteAnimator frame advance (loop / ping-pong / once).

#include "doctest.h"
#include "gbe/animation.hpp"

using gbe::Object;
using gbe::animation::Mode;
using gbe::animation::advance;

namespace {

Object sheet(int frames, int hold, Mode mode) {
    Object o;
    o.frame_count = static_cast<gbe::u16>(frames);
    o.frame = 0;
    o.anim_hold = static_cast<gbe::u16>(hold);
    o.anim_mode = static_cast<gbe::u8>(mode);
    o.anim_playing = true;
    o.anim_dir = 1;
    o.anim_tick = 0;
    return o;
}

void step(Object& o, int n = 1) {
    for (int i = 0; i < n; ++i) advance(o);
}

}  // namespace

TEST_CASE("M3.2 animation: loop advances and wraps") {
    Object o = sheet(3, 2, Mode::Loop);
    step(o, 1);
    CHECK(o.frame == 0);
    step(o, 1);
    CHECK(o.frame == 1);
    step(o, 2);
    CHECK(o.frame == 2);
    step(o, 2);
    CHECK(o.frame == 0);
}

TEST_CASE("M3.2 animation: ping-pong reverses at the ends") {
    Object o = sheet(3, 1, Mode::PingPong);
    step(o);  // 0 -> 1
    CHECK(o.frame == 1);
    step(o);  // 1 -> 2
    CHECK(o.frame == 2);
    step(o);  // reverse to 1
    CHECK(o.frame == 1);
    step(o);  // 1 -> 0
    CHECK(o.frame == 0);
    step(o);  // reverse to 1
    CHECK(o.frame == 1);
}

TEST_CASE("M3.2 animation: once stops on the last frame") {
    Object o = sheet(2, 1, Mode::Once);
    step(o);
    CHECK(o.frame == 1);
    CHECK(o.anim_playing);
    step(o);
    CHECK(o.frame == 1);
    CHECK_FALSE(o.anim_playing);
    step(o);
    CHECK(o.frame == 1);
}

TEST_CASE("M3.2 animation: hold 0 or paused does nothing") {
    Object o = sheet(2, 0, Mode::Loop);
    step(o, 5);
    CHECK(o.frame == 0);
    o.anim_hold = 1;
    o.anim_playing = false;
    step(o, 5);
    CHECK(o.frame == 0);
}
