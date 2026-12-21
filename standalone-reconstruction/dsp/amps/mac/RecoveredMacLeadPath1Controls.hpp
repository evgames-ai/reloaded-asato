#pragma once
#include "RecoveredMacLeadPath1Conditioner.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::amps::mac {

// Explicit OWN storage for the twelve normal inner callbacks. Slots denote
// callback order, not public knob names or commercial object/layout offsets.
// The zero initializers do NOT port Source construction/prepare/forcing.
struct LeadPath1FrontControlValues {
    std::array<float,8> raw{};
    float postGain=0.f;
};
struct LeadPath1BackControlValues {
    std::array<float,4> raw{};
    float preGain=0.f,postGain=0.f;
};
static_assert(sizeof(LeadPath1FrontControlValues)==36);
static_assert(sizeof(LeadPath1BackControlValues)==24);

// Source965a callbacks16c45f0..16c475c and16c48bc..16c4b34: store raw current;
// front slot0, back slot1 and back slot2 also interpolate their distinct11
// point tables, then normal libSystem __exp10f(dB*.05f). Separate FMUL/FDIV/
// FADD; below0 extrapolates, above1 saturates to the final y. No raw clamp,
// knob remapping, category rounding, smoothing, target writes or gain ramp.
// Finite input and valid slot required; own rejection preserves the whole
// output. Finite extremes may overflow intermediate dB/linear gain exactly as
// in the normal arithmetic; acceptance does not admit them to an audio core.
bool deliverLeadPath1FrontCurrent(unsigned slot,float current,
    LeadPath1FrontControlValues&) noexcept;
bool deliverLeadPath1BackCurrent(unsigned slot,float current,
    LeadPath1BackControlValues&) noexcept;

// Value-only effect of16aac34..16aad1c: FCVTZU on raw[5..7], dimensions{2,2,2},
// index=c0+2*(c1+2*c2), embedding16 copy, then raw[0..4]+embedding16. Includes
// the three converted indices and embedding cache, not a commercial ABI.
struct LeadPath1FrontInputFrame {
    std::array<std::uint32_t,3> categories{};
    std::array<float,16> embedding{};
    LeadPath1FrontInputs inputs{};
};
static_assert(sizeof(LeadPath1FrontInputFrame)==160);

// The existing normal-prepare model's128 embedding words have exact Source
// pins. Caller supplies live disjoint values/model/output and finite embedding
// data. Checks all8 raw values and category indices BEFORE any output write.
// FCVTZU truncates with ARM saturation (negative ->0); each result must be<2,
// otherwise this own bounds guard rejects rather than reading outside128.
// No MLP, projection, poll, callback pointer or public/owner dispatch occurs.
bool assembleLeadPath1FrontInputs(const LeadPath1FrontControlValues&,
    const LeadAlternateFrontModelData&,LeadPath1FrontInputFrame&) noexcept;

// Apple ARM64; inherits FPCR; no FP exception/errno/observer-order claims.
// Static and independent OWN evidence only; no Original-runtime/full amp GO.
} // namespace reloaded::dsp::amps::mac
