#pragma once
#include "../dsp/transpose/RecoveredTransposeProcessingBackend.hpp"
#include <array>
#include <cmath>
#include <math.h>

namespace reloaded::app::mac_transpose {
// Named namespace + external inline function: one function identity across TUs.
// Explicit app dependency on current-host cosf, not host=VM/Source cold proof.
inline bool hostCosf(void*,float angle,float& output) noexcept {
    output=::cosf(angle);return std::isfinite(output);
}
inline std::array<dsp::transpose::mac::CosineProvider,2> cosineProviders() noexcept {
    return {{{hostCosf,nullptr},{hostCosf,nullptr}}};
}
// Supplies function/context records only. Profile selection belongs to the
// ARM64 branch of NativeParameterBinding; generic parameters remain PE.
} // namespace reloaded::app::mac_transpose
