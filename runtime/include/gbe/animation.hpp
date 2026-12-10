#pragma once
// =============================================================================
// gbe/animation.hpp — advance sprite-sheet frames from clip data (M3.2).
//
// A SpriteAnimator component bakes hold/mode onto Object. Each game frame,
// advance_all() walks objects that have anim_hold > 0 and steps their picture
// when the hold counter expires. Scripts can still set self.frame or clear
// anim_playing to pause.
//
// Analogy: FrameCycle was turning a flip-book by hand in a script. This is a
// wind-up key: set the speed once and the book keeps flipping.
// =============================================================================

#include "gbe/object.hpp"

namespace gbe::animation {

// How the frame index moves after each hold period.
enum class Mode : u8 {
    Loop = 0,      // 0,1,...,n-1,0,1,...
    PingPong = 1,  // 0,1,...,n-1,n-2,...,1,0,1,...
    Once = 2,      // 0,1,...,n-1 then stop (anim_playing = false)
};

// One object: if it has a SpriteAnimator (anim_hold > 0) and is playing, maybe
// move to the next picture. Safe to call every frame on every object.
inline void advance(Object& o) {
    if (o.anim_hold == 0 || !o.anim_playing) return;
    if (o.frame_count <= 1) return;

    ++o.anim_tick;
    if (o.anim_tick < o.anim_hold) return;
    o.anim_tick = 0;

    const int last = static_cast<int>(o.frame_count) - 1;
    int next = static_cast<int>(o.frame);

    if (o.anim_mode == static_cast<u8>(Mode::Once)) {
        if (next >= last) {
            o.frame = static_cast<u16>(last);
            o.anim_playing = false;
            return;
        }
        o.set_frame(next + 1);
        return;
    }

    if (o.anim_mode == static_cast<u8>(Mode::PingPong)) {
        if (o.anim_dir >= 0) {
            if (next >= last) {
                o.anim_dir = -1;
                next = last > 0 ? last - 1 : 0;
            } else {
                ++next;
            }
        } else {
            if (next <= 0) {
                o.anim_dir = 1;
                next = last > 0 ? 1 : 0;
            } else {
                --next;
            }
        }
        o.set_frame(next);
        return;
    }

    // Loop (default).
    next = next >= last ? 0 : next + 1;
    o.set_frame(next);
}

inline void advance_all(Object* objects, int count) {
    if (!objects || count <= 0) return;
    for (int i = 0; i < count; ++i) advance(objects[i]);
}

}  // namespace gbe::animation
