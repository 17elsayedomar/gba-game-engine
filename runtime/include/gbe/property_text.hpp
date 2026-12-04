#pragma once
// =============================================================================
// gbe/property_text.hpp — reading script property values written as text.
//
// A GBE_PROPERTY's default is written as text ("1.5"), and the scene file stores
// values the same way. These functions turn that text into numbers. They are
// `constexpr`, so the same code runs in three places:
//   - in the GBA compiler, for the defaults in a script (gbe/script.hpp);
//   - in the editor and the code generator on the PC (core/scripts);
//   - in the unit tests.
// One parser everywhere means the editor and the game can never disagree about
// what "1.5" means.
//
// Fixed-point text must be exact: "0.1" is rejected, because 0.1 is not a whole
// number of 1/256ths (it would be 25.6 of them). See D-016.
// =============================================================================

#include "gbe/types.hpp"

namespace gbe::property_text {

enum class Result : u8 {
    Ok,
    Invalid,     // not a number in the expected form ("abc", "1.", "+3", " 1")
    NotExact,    // a valid decimal, but not a multiple of 1/256 (fixed only)
    OutOfRange,  // does not fit the type
};

// Fixed-point (24.8): "-12", "1.5", "0.00390625". At most 12 digits after the
// point. `raw` receives the value in 1/256ths; for NotExact it receives the
// nearest lower value (so callers can name the closest values).
constexpr Result parse_fixed(const char* text, s32& raw) {
    const char* p = text;
    bool negative = false;
    if (*p == '-') {
        negative = true;
        ++p;
    }
    if (*p < '0' || *p > '9') return Result::Invalid;
    long long whole = 0;
    for (; *p >= '0' && *p <= '9'; ++p) {
        whole = whole * 10 + (*p - '0');
        if (whole > 8'388'608) return Result::OutOfRange;
    }
    long long numerator = 0;  // the digits after the point, as a whole number...
    long long denominator = 1;  // ...over 10^(number of digits)
    if (*p == '.') {
        ++p;
        if (*p < '0' || *p > '9') return Result::Invalid;
        for (int digits = 0; *p >= '0' && *p <= '9'; ++p, ++digits) {
            if (digits == 12) return Result::Invalid;
            numerator = numerator * 10 + (*p - '0');
            denominator *= 10;
        }
    }
    if (*p != '\0') return Result::Invalid;

    long long scaled = numerator * 256;  // the fraction in 1/256ths, times the denominator
    long long value = whole * 256 + scaled / denominator;
    if (negative) value = -value;
    if (value > 0x7FFF'FFFFLL || value < -0x8000'0000LL) return Result::OutOfRange;
    if (scaled % denominator != 0) {
        // The exact value lies between two steps; report the lower one.
        raw = static_cast<s32>(negative ? value - 1 : value);
        return Result::NotExact;
    }
    raw = static_cast<s32>(value);
    return Result::Ok;
}

// Whole number: "-3", "100". Range of a 32-bit int.
constexpr Result parse_int(const char* text, s32& value) {
    const char* p = text;
    bool negative = false;
    if (*p == '-') {
        negative = true;
        ++p;
    }
    if (*p < '0' || *p > '9') return Result::Invalid;
    long long v = 0;
    for (; *p >= '0' && *p <= '9'; ++p) {
        v = v * 10 + (*p - '0');
        if (v > 0x8000'0000LL) return Result::OutOfRange;
    }
    if (*p != '\0') return Result::Invalid;
    if (negative) v = -v;
    if (v > 0x7FFF'FFFFLL) return Result::OutOfRange;
    value = static_cast<s32>(v);
    return Result::Ok;
}

// "true" or "false", nothing else.
constexpr Result parse_bool(const char* text, bool& value) {
    auto equals = [](const char* a, const char* b) {
        while (*a && *a == *b) {
            ++a;
            ++b;
        }
        return *a == *b;
    };
    if (equals(text, "true")) {
        value = true;
        return Result::Ok;
    }
    if (equals(text, "false")) {
        value = false;
        return Result::Ok;
    }
    return Result::Invalid;
}

}  // namespace gbe::property_text
