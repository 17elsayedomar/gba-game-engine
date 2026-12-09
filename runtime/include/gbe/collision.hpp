#pragma once
// =============================================================================
// gbe/collision.hpp — axis-aligned box overlap and solid push-out (M2.4).
//
// Each Object may carry a BoxCollider baked into col_w / col_h (0 = none).
// The box sits at world (x,y) plus an optional pixel offset. Analogy: two sticky
// notes on a desk — they "collide" when their areas share any interior.
//
// After scripts move objects, call resolve_solids so solid movers are pushed out
// of static solids. Non-solid boxes are triggers only (overlaps still works).
// M2.4 uses each object's x/y as world (fine for root objects).
// =============================================================================

#include "gbe/object.hpp"
#include "gbe/types.hpp"

namespace gbe::collision {

// Integer pixel rectangle. Right/bottom edges are exclusive for "touching":
// two boxes that only share an edge do not overlap.
struct Rect {
    int x = 0;
    int y = 0;
    int w = 0;
    int h = 0;
};

inline bool overlaps(Rect a, Rect b) {
    return a.w > 0 && a.h > 0 && b.w > 0 && b.h > 0 && a.x < b.x + b.w && a.x + a.w > b.x &&
           a.y < b.y + b.h && a.y + a.h > b.y;
}

// World-space box for one object (x/y treated as world; see file comment).
inline Rect world_rect(const Object& o) {
    if (!o.has_collider()) return {};
    return {o.x.to_int() + o.col_ox, o.y.to_int() + o.col_oy, static_cast<int>(o.col_w),
            static_cast<int>(o.col_h)};
}

inline bool overlaps(const Object& a, const Object& b) { return overlaps(world_rect(a), world_rect(b)); }

// Move `mover` the shortest distance so its solid box no longer overlaps `wall`.
// Prefers the axis with the smaller penetration (classic AABB separation).
inline void push_out(Object& mover, const Object& wall) {
    const Rect m = world_rect(mover);
    const Rect w = world_rect(wall);
    if (!overlaps(m, w)) return;

    const int overlap_l = (m.x + m.w) - w.x;
    const int overlap_r = (w.x + w.w) - m.x;
    const int overlap_t = (m.y + m.h) - w.y;
    const int overlap_b = (w.y + w.h) - m.y;

    int dx = 0;
    int dy = 0;
    const int min_x = overlap_l < overlap_r ? overlap_l : overlap_r;
    const int min_y = overlap_t < overlap_b ? overlap_t : overlap_b;
    if (min_x < min_y) {
        dx = overlap_l < overlap_r ? -overlap_l : overlap_r;
    } else {
        dy = overlap_t < overlap_b ? -overlap_t : overlap_b;
    }
    mover.x += dx;
    mover.y += dy;
}

// Pairwise solid resolution. Static objects never move. Call after scripts.
// A few passes so an object jammed in a corner can settle against two walls.
inline void resolve_solids(Object* objects, int count) {
    if (!objects || count <= 0) return;
    for (int pass = 0; pass < 3; ++pass) {
        for (int i = 0; i < count; ++i) {
            Object& a = objects[i];
            if (!a.has_collider() || !a.col_solid) continue;
            for (int j = i + 1; j < count; ++j) {
                Object& b = objects[j];
                if (!b.has_collider() || !b.col_solid) continue;
                if (!overlaps(a, b)) continue;
                if (a.col_static && b.col_static) continue;
                if (a.col_static) {
                    push_out(b, a);
                } else if (b.col_static) {
                    push_out(a, b);
                } else {
                    // Both dynamic: move the earlier object (deterministic).
                    push_out(a, b);
                }
            }
        }
    }
}

}  // namespace gbe::collision
