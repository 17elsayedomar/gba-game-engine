#pragma once
// =============================================================================
// gbe/script.hpp — everything a script in scripts/ needs. Include this one file.
//
// A SCRIPT is a normal C++ struct with an update() function, attached to a
// GameObject in the editor (D-017):
//
//     struct PlayerController {
//         GBE_PROPERTY(gbe::fixed, speed, "1.5", "Pixels moved per frame")
//         void update(gbe::Object& self);
//     };
//
// The generated code creates one copy of the struct per object that uses it,
// and calls update() once per frame, in the order the objects appear in the
// scene. `self` is that object: change self.x / self.y to move, and
// self.set_frame(n) (or self.frame = n) to pick a picture from a sprite sheet.
//
// GBE_PROPERTY(type, name, "default", "help") declares a normal member
// variable, and also marks it for the editor: a small scanner (not a compiler,
// not an AI) reads these lines, and the Inspector shows them as fields. The
// values set in the editor replace the default when the scene loads.
//   - Types so far: gbe::fixed, int, bool.
//   - Write the whole GBE_PROPERTY(...) on one line, with plain text in quotes.
//   - The default must be exact: "0.1" does not fit gbe::fixed (see fixed.hpp).
//     A wrong default stops the build with an error that names
//     the_default_text_of_a_GBE_PROPERTY_is_invalid.
// =============================================================================

#include <type_traits>

#include "gbe/fixed.hpp"
#include "gbe/input.hpp"
#include "gbe/object.hpp"
#include "gbe/property_text.hpp"
#include "gbe/types.hpp"

namespace gbe::property_text {

// Deliberately never defined and not constexpr: calling it at compile time is
// an error, and its name appears in the compiler's message.
void the_default_text_of_a_GBE_PROPERTY_is_invalid();

// Turns a GBE_PROPERTY default into a value of type T, while compiling.
template <typename T>
consteval T default_value(const char* text) {
    if constexpr (std::is_same_v<T, fixed>) {
        s32 raw = 0;
        if (parse_fixed(text, raw) != Result::Ok) the_default_text_of_a_GBE_PROPERTY_is_invalid();
        return fixed::from_raw(raw);
    } else if constexpr (std::is_same_v<T, int>) {
        s32 value = 0;
        if (parse_int(text, value) != Result::Ok) the_default_text_of_a_GBE_PROPERTY_is_invalid();
        return value;
    } else if constexpr (std::is_same_v<T, bool>) {
        bool value = false;
        if (parse_bool(text, value) != Result::Ok) the_default_text_of_a_GBE_PROPERTY_is_invalid();
        return value;
    } else {
        static_assert(std::is_same_v<T, fixed>, "GBE_PROPERTY types so far: gbe::fixed, int, bool");
    }
}

}  // namespace gbe::property_text

// The help text is only for the editor; the compiler ignores it.
#define GBE_PROPERTY(type, name, default_text, help) \
    type name = ::gbe::property_text::default_value<type>(default_text);
