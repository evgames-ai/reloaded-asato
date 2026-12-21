#pragma once

#include <array>

namespace reloaded::dsp::timefx::tape::mac::outer {

using Block32 = std::array<float, 32>;

struct SmoothInputs {
    float target;
    float coefficient;
    float current;
};

struct DriveResult {
    Block32 scaled;
    float current;
};

struct DcInputs {
    SmoothInputs smooth;
    Block32 audio;
};

struct DcResult {
    Block32 audio;
    float current;
};

struct FilterInputs {
    float b0;
    float b1;
    float a;
    float h0;
    float h1;
    Block32 audio;
};

struct FilterResult {
    Block32 audio;
    float h0;
    float h1;
};

struct FollowerInputs {
    float peak;
    float coefficient;
    float envelope;
};

struct FollowerResult {
    float envelope;
    float last;
};

// Logical OWN values; these aggregates have no native object-layout meaning.
// Caller supplies fully initialized live objects, exclusive access, and result
// storage wholly disjoint from the caller's input object. Inputs are by value.
// Old result bytes are never read. False leaves every result byte unchanged;
// true publishes every result field after local validation and computation.
// Used inputs and each separate SUB/MUL/final FMA result must be finite. A fused
// product has no separate rounding or finitude check. Finite coefficients and
// histories have no invented public interval. Peak permits -0, rejects all
// negative nonzero words, and is already selected/reduced by the caller.
// Apple ARM64 with inherited exact FPCR 0 or 0x01000000 only. No FP register
// writes, scope changes, allocation, timing/model/default/provider or fallback.
// Arithmetic can affect FPSR flags; no status rollback is promised.
bool drive32(SmoothInputs input, DriveResult& result) noexcept;
bool dc32(DcInputs input, DcResult& result) noexcept;
bool filter32(FilterInputs input, FilterResult& result) noexcept;
bool followerTail(FollowerInputs input, FollowerResult& result) noexcept;

} // namespace reloaded::dsp::timefx::tape::mac::outer
