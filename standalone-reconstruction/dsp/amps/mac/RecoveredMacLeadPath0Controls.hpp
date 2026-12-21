#pragma once
#include "RecoveredMacLeadPath0Conditioner.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::amps::mac {

// OWN semantic values for twelve normal inner callbacks; slots are ordinal,
// not public knob names or Source object offsets. Zero initializers do not
// reconstruct Source construction, prepare, forcing or callback scheduling.
struct LeadPath0FrontControlValues {
    std::array<float,8> raw{};
    float postGain=0.f;
};
struct LeadPath0BackControlValues {
    std::array<float,4> raw{};
    float preGain=0.f,postGain=0.f;
};
static_assert(sizeof(LeadPath0FrontControlValues)==36);
static_assert(sizeof(LeadPath0BackControlValues)==24);

// Source965a16c50ac..16c548c: store raw current. Front0,Back1,Back2 also
// interpolate distinct11-point tables, followed by libSystem __exp10f(dB*.05).
// Front0 sets postGain, Back1 sets POST, Back2 sets PRE. These are path0
// bindings, not offsets/names transferred from path1. Separate FMUL then FDIV
// then FADD, below0 extrapolation and above1 final-y saturation, no raw clamp.
// Finite current and valid slot required; rejection preserves the output.
// Finite extremes can overflow the arithmetic/gain just as normal Source;
// a callback's success alone does not admit its values to an audio core.
bool deliverLeadPath0FrontCurrent(unsigned slot,float current,
    LeadPath0FrontControlValues&) noexcept;
bool deliverLeadPath0BackCurrent(unsigned slot,float current,
    LeadPath0BackControlValues&) noexcept;

// Value-only front wrapper effect: FCVTZU raw[5..7], dimensions{2,2,2},
// index=c0+2*(c1+2*c2), then Raw21=raw[0..4]+embedding16. Source builds Raw21
// on its stack; this OWN trace/cache is not the commercial object ABI.
struct LeadPath0FrontInputFrame {
    std::array<std::uint32_t,3> categories{};
    std::array<float,16> embedding{};
    LeadPath0FrontInputs inputs{};
};
static_assert(sizeof(LeadPath0FrontInputFrame)==160);

// Requires live, initialized, disjoint values/model/output and finite active
// embedding data. All8 raw values and converted indices are checked before
// any output write. ARM FCVTZU truncation/saturation (negative finite ->0),
// each index must be<2; this OWN bounds guard prevents out-of-range reads.
// No MLP, projection, poll/force, smoothing or public/owner dispatch.
bool assembleLeadPath0FrontInputs(const LeadPath0FrontControlValues&,
    const LeadFrontModelData&,LeadPath0FrontInputFrame&) noexcept;

// Apple ARM64; inherits FPCR. No exception/errno/observer-order claims.
// Static + OWN evidence only, not Original-runtime or whole-chain GO.
} // namespace reloaded::dsp::amps::mac
