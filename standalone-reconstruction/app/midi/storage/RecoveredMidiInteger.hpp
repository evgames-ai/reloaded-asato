#pragma once
#include <cstdint>

namespace reloaded::midi::storage {
// Numeric mutation performed by PropertyTypeInt64's callback 14194b9b0.
// Conversion to int64 and JUCE model/serializer operations are separate stages.
// The source tests the upper bound first; preserve that order for any bounds.
constexpr std::int64_t clampOriginalMidiInteger(std::int64_t value,
                                               std::int64_t minimum,
                                               std::int64_t maximum) noexcept {
    return value > maximum ? maximum : value < minimum ? minimum : value;
}
}
