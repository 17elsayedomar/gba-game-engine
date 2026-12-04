#pragma once
// =============================================================================
// gbe/object.hpp — a GameObject while the game runs.
//
// In the editor an object has a name, components and a place in the hierarchy.
// On the GBA only what can change while playing is kept; everything else was
// decided when building. Each generated scene has a table of these, one per
// object, in hierarchy order (gen_scene_*.cpp: `objects`).
// =============================================================================

#include "gbe/fixed.hpp"

namespace gbe {

struct Object {
    // Position in pixels, relative to the parent object (or to the screen's
    // top-left corner if it has none). Sprites are drawn at the whole-pixel part.
    fixed x;
    fixed y;
};

}  // namespace gbe
