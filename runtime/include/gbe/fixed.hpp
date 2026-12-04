#pragma once
// =============================================================================
// gbe/fixed.hpp — numbers with a fraction, without floating point (D-016).
//
// The GBA's CPU has no hardware for decimal numbers, and doing them in software
// ("float") is slow and can round differently between machines (D-008). So the
// engine stores fractions as whole numbers that count 1/256ths:
//
//     1.5 pixels  is stored as  1.5 x 256 = 384
//
// This is called 24.8 fixed-point: in a 32-bit integer, 24 bits hold the whole
// part and the lowest 8 bits the fraction. Adding works like normal integers.
// Multiplying needs one extra step: 384 x 384 counts 1/65536ths, so the result
// is shifted right by 8 to count 1/256ths again.
//
// Positions and speeds in scripts use gbe::fixed. A sprite can only be drawn at
// whole pixels, so the engine uses to_int(), which rounds down.
//
// Range: about -8,388,608 to +8,388,607, in steps of 1/256 (0.00390625).
// =============================================================================

#include "gbe/types.hpp"

namespace gbe {

struct fixed {
    static constexpr int kFractionBits = 8;
    static constexpr s32 kOne = 1 << kFractionBits;  // 256 = the stored value of 1.0

    s32 raw = 0;  // the stored number of 1/256ths

    constexpr fixed() = default;
    // A whole number: fixed(3) is 3.0. Not `explicit`, so `self.x += 1` means one pixel.
    constexpr fixed(int whole) : raw(whole * kOne) {}

    static constexpr fixed from_raw(s32 raw_value) {
        fixed f;
        f.raw = raw_value;
        return f;
    }

    // The whole part, rounded down: 1.75 -> 1, and -0.5 -> -1 (towards minus
    // infinity, so a sprite moving left does not stick at 0 for two pixels).
    constexpr int to_int() const { return raw >> kFractionBits; }

    constexpr fixed operator-() const { return from_raw(-raw); }

    constexpr fixed& operator+=(fixed other) {
        raw += other.raw;
        return *this;
    }
    constexpr fixed& operator-=(fixed other) {
        raw -= other.raw;
        return *this;
    }
    // The product is computed in 64 bits, so 200 x 200 does not overflow on the way.
    constexpr fixed& operator*=(fixed other) {
        raw = static_cast<s32>((static_cast<long long>(raw) * other.raw) >> kFractionBits);
        return *this;
    }
    // Division is slow on the GBA (no hardware divide); avoid it in loops. Rounds towards zero.
    constexpr fixed& operator/=(fixed other) {
        raw = static_cast<s32>((static_cast<long long>(raw) * kOne) / other.raw);
        return *this;
    }

    friend constexpr fixed operator+(fixed a, fixed b) { return a += b; }
    friend constexpr fixed operator-(fixed a, fixed b) { return a -= b; }
    friend constexpr fixed operator*(fixed a, fixed b) { return a *= b; }
    friend constexpr fixed operator/(fixed a, fixed b) { return a /= b; }

    friend constexpr bool operator==(fixed a, fixed b) { return a.raw == b.raw; }
    friend constexpr bool operator!=(fixed a, fixed b) { return a.raw != b.raw; }
    friend constexpr bool operator<(fixed a, fixed b) { return a.raw < b.raw; }
    friend constexpr bool operator<=(fixed a, fixed b) { return a.raw <= b.raw; }
    friend constexpr bool operator>(fixed a, fixed b) { return a.raw > b.raw; }
    friend constexpr bool operator>=(fixed a, fixed b) { return a.raw >= b.raw; }
};

}  // namespace gbe
