#pragma once
// =============================================================================
// gbe/object.hpp — a GameObject while the game runs.
//
// In the editor an object has a name, components and a place in the hierarchy.
// On the GBA only what can change while playing is kept; everything else was
// decided when building. Each generated scene has a table of these, one per
// object, in hierarchy order (gen_scene_*.cpp: `objects`).
//
// Scripts receive `self` as a reference to one of these. Change x/y to move
// in the WORLD (not necessarily on screen); change frame (or call set_frame)
// to pick a picture from a sprite sheet. place_sprites() writes
// screen = world − gbe::camera into the shadow OAM.
// =============================================================================

#include "gbe/fixed.hpp"
#include "gbe/types.hpp"

namespace gbe {

struct Object {
    // World position in pixels, relative to the parent (or to the world origin
    // if it has none). Sprites are drawn at world − camera (whole pixels).
    fixed x;
    fixed y;

    // Sprite sheet binding. Filled by the generated scene load when this object
    // has a SpriteRenderer; left at the defaults when it does not.
    //   sprite_index     OAM entry (0-127), or -1 if this object has no sprite
    //   frame            which picture of the sheet to show (0 = first)
    //   frame_count      how many pictures the sheet has
    //   first_tile       VRAM tile index of frame 0
    //   tiles_per_frame  how many 8x8 tiles one frame uses (e.g. 4 for 16x16)
    s16 sprite_index = -1;
    u16 frame = 0;
    u16 frame_count = 1;
    u16 first_tile = 0;
    u16 tiles_per_frame = 1;

    // Picks a picture from the sheet. Out-of-range values are clamped so a
    // script never points the sprite at random tiles in VRAM.
    void set_frame(int next) {
        if (next < 0) next = 0;
        if (frame_count > 0 && next >= static_cast<int>(frame_count)) {
            next = static_cast<int>(frame_count) - 1;
        }
        frame = static_cast<u16>(next);
    }

    // VRAM tile for the current frame (clamped). Used by place_sprites().
    u16 tile_index() const {
        u16 f = frame;
        if (frame_count > 0 && f >= frame_count) f = static_cast<u16>(frame_count - 1);
        return static_cast<u16>(first_tile + f * tiles_per_frame);
    }

    // BoxCollider (M2.4). col_w/col_h of 0 means "no collider". The box is at
    // world (x,y) plus col_ox/col_oy. solid boxes block each other in
    // gbe::collision::resolve_solids; static ones never get pushed. Non-solid
    // boxes are triggers (scripts call gbe::collision::overlaps).
    u16 col_w = 0;
    u16 col_h = 0;
    s16 col_ox = 0;
    s16 col_oy = 0;
    bool col_solid = true;
    bool col_static = false;

    bool has_collider() const { return col_w > 0 && col_h > 0; }

    // SpriteAnimator (M3.2). anim_hold of 0 means "no clip" (scripts may still
    // call set_frame). hold = how many game frames to show one picture.
    // anim_mode: 0 = loop, 1 = ping-pong, 2 = once (see gbe/animation.hpp).
    u16 anim_hold = 0;
    u8 anim_mode = 0;
    u16 anim_tick = 0;
    s8 anim_dir = 1;  // +1 forward / -1 back (ping-pong)
    bool anim_playing = true;

    bool has_animator() const { return anim_hold > 0; }
};

}  // namespace gbe
