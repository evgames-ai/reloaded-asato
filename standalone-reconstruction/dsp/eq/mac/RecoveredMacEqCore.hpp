#pragma once
#include "../RecoveredStereoEq.hpp"

// Arithmetic profile of prepared965a ARM64. Existing PE APIs/states unchanged.
// Numeric designer/cascade: CORE_QUALIFICATION.json; FPCR=0 finite profile.
// FZ1 and variable outer gain ramps are pending the separately reviewed suite.
namespace reloaded::dsp::eq::mac {
using StageBypassFlags=std::array<std::uint8_t,11>;
EqBiquadCoefficients coefficients(RecoveredFilterType,float frequency,float q,float linearGain) noexcept;
EqBiquadCoefficients updateBand(DynamicBand&,bool force) noexcept;
void processChunk4(float* left,float* right,EqCascade11State&) noexcept;
void processDynamicBlock32(float* left,float* right,DynamicEqState&) noexcept;
void prepareNumericInner(DynamicEqState&,const StageBypassFlags&) noexcept;
void processStereoGainBlock32(float* left,float* right,GainState&) noexcept;
} // namespace reloaded::dsp::eq::mac
