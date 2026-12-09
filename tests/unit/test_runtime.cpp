// Runtime code that does not touch the hardware, compiled for the PC:
// gbe::fixed, the property text parser, and the button logic (M2.1).

#include <initializer_list>

#include "doctest/doctest.h"
#include "gbe/camera.hpp"
#include "gbe/collision.hpp"
#include "gbe/fixed.hpp"
#include "gbe/input.hpp"
#include "gbe/object.hpp"
#include "gbe/property_text.hpp"
#include "gbe/script.hpp"

using gbe::fixed;
using gbe::s32;
namespace pt = gbe::property_text;

TEST_CASE("fixed: 24.8 arithmetic") {
    constexpr fixed a = fixed::from_raw(384);  // 1.5
    static_assert(a.raw == 384);
    static_assert(fixed(3).raw == 768);
    CHECK((a + a).raw == 768);
    CHECK((a - fixed(2)).raw == -128);
    CHECK((a * a).raw == 576);             // 2.25
    CHECK((fixed(200) * fixed(200)).raw == 40000 * 256);  // no overflow on the way
    CHECK((fixed(3) / fixed(2)).raw == 384);
    CHECK((-a).raw == -384);
    CHECK(a > fixed(1));
    CHECK(a < fixed(2));
    CHECK(fixed(2) == fixed::from_raw(512));

    fixed x = 10;
    x += 1;  // a whole number means pixels
    CHECK(x.raw == 11 * 256);
}

TEST_CASE("M2.3 camera: screen = world - camera (fixed)") {
    gbe::camera::reset();
    CHECK(gbe::camera::x == fixed{});
    CHECK(gbe::camera::y == fixed{});
    gbe::camera::x = 40;
    gbe::camera::y = 20;
    const fixed world_x = 100;
    const fixed world_y = 60;
    CHECK((world_x - gbe::camera::x).to_int() == 60);
    CHECK((world_y - gbe::camera::y).to_int() == 40);
    gbe::camera::reset();
}

TEST_CASE("fixed: to_int rounds down, also below zero") {
    CHECK(fixed::from_raw(448).to_int() == 1);    // 1.75
    CHECK(fixed::from_raw(-128).to_int() == -1);  // -0.5
    CHECK(fixed::from_raw(-256).to_int() == -1);
    CHECK(fixed::from_raw(255).to_int() == 0);
}

TEST_CASE("property text: fixed values must be exact multiples of 1/256") {
    s32 raw = 0;
    CHECK(pt::parse_fixed("1.5", raw) == pt::Result::Ok);
    CHECK(raw == 384);
    CHECK(pt::parse_fixed("-12", raw) == pt::Result::Ok);
    CHECK(raw == -3072);
    CHECK(pt::parse_fixed("0.00390625", raw) == pt::Result::Ok);
    CHECK(raw == 1);
    CHECK(pt::parse_fixed("2.250", raw) == pt::Result::Ok);
    CHECK(raw == 576);

    CHECK(pt::parse_fixed("0.1", raw) == pt::Result::NotExact);
    CHECK(raw == 25);  // closest values: 25/256 = 0.09765625 and 26/256
    CHECK(pt::parse_fixed("-0.1", raw) == pt::Result::NotExact);
    CHECK(raw == -26);

    for (const char* bad : {"", "-", "abc", "1.", ".5", "+3", " 1", "1 ", "1,5", "1.5.0", "0.1234567890123"}) {
        CAPTURE(bad);
        CHECK(pt::parse_fixed(bad, raw) == pt::Result::Invalid);
    }
    CHECK(pt::parse_fixed("8388607.99609375", raw) == pt::Result::Ok);
    CHECK(raw == 0x7FFF'FFFF);
    CHECK(pt::parse_fixed("8388608", raw) == pt::Result::OutOfRange);
    CHECK(pt::parse_fixed("-8388608", raw) == pt::Result::Ok);
    CHECK(pt::parse_fixed("99999999999", raw) == pt::Result::OutOfRange);
}

TEST_CASE("property text: int and bool") {
    s32 v = 0;
    CHECK(pt::parse_int("-3", v) == pt::Result::Ok);
    CHECK(v == -3);
    CHECK(pt::parse_int("2147483647", v) == pt::Result::Ok);
    CHECK(pt::parse_int("2147483648", v) == pt::Result::OutOfRange);
    CHECK(pt::parse_int("-2147483648", v) == pt::Result::Ok);
    CHECK(v == -2147483647 - 1);
    CHECK(pt::parse_int("1.0", v) == pt::Result::Invalid);
    bool b = false;
    CHECK(pt::parse_bool("true", b) == pt::Result::Ok);
    CHECK(b);
    CHECK(pt::parse_bool("false", b) == pt::Result::Ok);
    CHECK(!b);
    CHECK(pt::parse_bool("True", b) == pt::Result::Invalid);
    CHECK(pt::parse_bool("1", b) == pt::Result::Invalid);
}

namespace {
struct ExampleScript {
    GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame")
    GBE_PROPERTY(int, lives, "3", "Lives at the start")
    GBE_PROPERTY(bool, can_jump, "true", "Whether A jumps")
};
}  // namespace

TEST_CASE("GBE_PROPERTY declares members with compile-time defaults") {
    ExampleScript s;
    CHECK(s.speed.raw == 384);
    CHECK(s.lives == 3);
    CHECK(s.can_jump);
}

TEST_CASE("input: held, pressed and released from KEYINPUT values") {
    using gbe::Key;
    namespace input = gbe::input;
    const gbe::u16 nothing = input::kAllKeys;  // all bits 1 = all buttons up
    const gbe::u16 right = static_cast<gbe::u16>(nothing & ~static_cast<gbe::u16>(Key::Right));

    input::update(nothing);
    input::update(nothing);
    CHECK(!input::held(Key::Right));

    input::update(right);  // frame 1: Right goes down
    CHECK(input::held(Key::Right));
    CHECK(input::pressed(Key::Right));
    CHECK(!input::released(Key::Right));
    CHECK(!input::held(Key::Left));

    input::update(right);  // frame 2: still down
    CHECK(input::held(Key::Right));
    CHECK(!input::pressed(Key::Right));

    input::update(nothing);  // frame 3: up again
    CHECK(!input::held(Key::Right));
    CHECK(input::released(Key::Right));

    input::update(0xFFFF);  // bits above the ten buttons are ignored
    CHECK(!input::held(Key::A));
}

TEST_CASE("M2.4 collision: AABB overlaps uses exclusive edges") {
    using gbe::collision::Rect;
    using gbe::collision::overlaps;
    CHECK(overlaps(Rect{0, 0, 16, 16}, Rect{8, 8, 16, 16}));
    CHECK(!overlaps(Rect{0, 0, 16, 16}, Rect{16, 0, 16, 16}));  // touch right edge
    CHECK(!overlaps(Rect{0, 0, 16, 16}, Rect{0, 16, 16, 16}));  // touch bottom edge
    CHECK(!overlaps(Rect{0, 0, 0, 16}, Rect{0, 0, 16, 16}));    // zero size
}

TEST_CASE("M2.4 collision: resolve_solids pushes mover out of static wall") {
    gbe::Object objs[2]{};
    objs[0].x = 90;  // would overlap wall at x=100 (both 16 wide)
    objs[0].y = 50;
    objs[0].col_w = 16;
    objs[0].col_h = 16;
    objs[0].col_solid = true;
    objs[0].col_static = false;

    objs[1].x = 100;
    objs[1].y = 50;
    objs[1].col_w = 16;
    objs[1].col_h = 16;
    objs[1].col_solid = true;
    objs[1].col_static = true;

    CHECK(gbe::collision::overlaps(objs[0], objs[1]));
    gbe::collision::resolve_solids(objs, 2);
    CHECK(!gbe::collision::overlaps(objs[0], objs[1]));
    CHECK(objs[0].x.to_int() == 84);  // 100 - 16
    CHECK(objs[1].x.to_int() == 100);  // static unchanged
}

TEST_CASE("M2.4 collision: non-solid trigger does not push") {
    gbe::Object objs[2]{};
    objs[0].x = 90;
    objs[0].y = 50;
    objs[0].col_w = 16;
    objs[0].col_h = 16;
    objs[0].col_solid = true;

    objs[1].x = 100;
    objs[1].y = 50;
    objs[1].col_w = 16;
    objs[1].col_h = 16;
    objs[1].col_solid = false;  // trigger

    CHECK(gbe::collision::overlaps(objs[0], objs[1]));
    gbe::collision::resolve_solids(objs, 2);
    CHECK(objs[0].x.to_int() == 90);  // not pushed
    CHECK(gbe::collision::overlaps(objs[0], objs[1]));
}

TEST_CASE("M2.2: Object set_frame clamps and tile_index follows the sheet") {
    gbe::Object o;
    o.first_tile = 10;
    o.tiles_per_frame = 4;
    o.frame_count = 3;
    CHECK(o.tile_index() == 10);  // frame 0

    o.set_frame(2);
    CHECK(o.frame == 2);
    CHECK(o.tile_index() == 18);  // 10 + 2*4

    o.set_frame(99);
    CHECK(o.frame == 2);  // clamped to last
    CHECK(o.tile_index() == 18);

    o.set_frame(-3);
    CHECK(o.frame == 0);
    CHECK(o.tile_index() == 10);

    o.frame = 100;  // direct assign out of range: tile_index still clamps
    CHECK(o.tile_index() == 18);
}
