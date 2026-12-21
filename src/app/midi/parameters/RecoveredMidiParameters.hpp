#pragma once

#include <cstdint>

namespace reloaded::midi::parameters
{
// Logical model values, before parameterActiveToBypass or DSP remapping.
enum class ParameterKind : std::uint32_t
{
    continuous, integer, boolean, enumeration, unsupported
};

struct ParameterMapping
{
    ParameterKind kind = ParameterKind::unsupported;
    float minimum = 0.0f, maximum = 1.0f;
    float step = 0.0f, skew = 1.0f;
    std::uint32_t enumCount = 0;
};

// Construct the POD off the audio thread from ParameterSpec:
// doubleProperty -> continuous; intProperty -> integer; boolProperty ->
// boolean; enumProperty -> enumeration. Cast min/max/step/skew to float.
// Enums in this product have consecutive numeric values 0..enumCount-1.
// Integer mappings ignore skew. Boolean mappings do not invert active/bypass.
bool isValidMapping (const ParameterMapping&) noexcept;

// Pure original mapping leaves, without the downstream model legalizer.
// Preconditions: valid mapping; finite input; numeric values within the
// documented model domain; default nearest-even FP rounding, without fast-math
// or FP contraction. CRT error/underflow side effects are omitted. No heap,
// locks, callbacks, device or clock access.
float toNormalized (const ParameterMapping&, float modelValue) noexcept;
float fromNormalized (const ParameterMapping&, float normalized) noexcept;
float legalizeModelValue (const ParameterMapping&, float modelValue) noexcept;

// Mapping + original model legalizer. Reject unsupported metadata/nonfinite
// values without changing output. Enum/bool toggle is available only for a
// boolean or a two-choice enum, matching the original installed callbacks.
bool applyNormalized (const ParameterMapping&, float normalized, float& output) noexcept;
bool applyIncrement (const ParameterMapping&, float current, std::int32_t increment,
                     float& output) noexcept;
bool applyToggle (const ParameterMapping&, float current, float& output) noexcept;
} // namespace reloaded::midi::parameters
