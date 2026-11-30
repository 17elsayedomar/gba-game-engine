#pragma once
// =============================================================================
// gbe/types.hpp — short names for fixed-size integer types.
//
// On the GBA the exact size of a number matters: hardware registers are 16 or
// 32 bits wide, and a tile row is exactly 32 bits. "int" happens to be 32 bits
// on the GBA's ARM CPU, but writing u16/u32 says what we mean.
//   u8/u16/u32 = unsigned 8/16/32-bit,   s8/s16/s32 = signed.
// =============================================================================

#include <cstdint>

namespace gbe {

using u8 = std::uint8_t;
using u16 = std::uint16_t;
using u32 = std::uint32_t;
using s8 = std::int8_t;
using s16 = std::int16_t;
using s32 = std::int32_t;

}  // namespace gbe
