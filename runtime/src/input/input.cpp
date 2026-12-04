#include "gbe/input.hpp"

namespace gbe::input {
namespace {

// Bits set = button down (the opposite of the register, see input.hpp).
u16 current = 0;
u16 previous = 0;

u16 bit(Key key) { return static_cast<u16>(key); }

}  // namespace

void update(u16 keyinput) {
    previous = current;
    current = static_cast<u16>(~keyinput & kAllKeys);  // flip: 0 in the register = down
}

bool held(Key key) { return (current & bit(key)) != 0; }
bool pressed(Key key) { return (current & ~previous & bit(key)) != 0; }
bool released(Key key) { return (~current & previous & bit(key)) != 0; }

}  // namespace gbe::input
