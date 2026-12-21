#pragma once
#include "RecoveredCabIR.hpp"
#include <cstddef>
#include <vector>
namespace reloaded::dsp::cab {
struct CustomIRPreparationInfo {
    std::size_t usedInputFrames=0,resampledFrames=0,minimumPhaseFFTFrames=0;
    double fileSampleRate=0.;
};
enum class CustomIRPreparationProfile { windowsPe, macArm64 };
// Source file policy140540d20→141b71bf0→141b6a2a0/141b71480.
// First-channel PCM, at most48000 input frames; spectral resample to48k,
// minimum-phase conversion, first1024 samples and original64-sample cos tail.
// Worker thread only: allocates temporary FFT storage and may throw bad_alloc.
// Native qualified boundary: fileFs16..192k, >=2 used/resampled frames,
// finite samples with abs<=16. Rejects before changing destination/metadata.
// File decoding itself is a separate adapter, not part of this pure math API.
bool prepareCustomImpulse48k(const float* firstChannel,std::size_t frames,double fileSampleRate,
                             std::array<float,impulseLength>& destination,
                             CustomIRPreparationInfo* info=nullptr,
                             CustomIRPreparationProfile profile=CustomIRPreparationProfile::windowsPe);
namespace detail {
// Recovered FFT leaf1405589b0, exposed only for numeric qualification.
struct IRComplex {double real=0.,imaginary=0.;};
void customIRRadix2(IRComplex* data,unsigned length) noexcept;
void customIRInverseRadix2(IRComplex* data,unsigned length) noexcept;
void customIRTransform(std::vector<IRComplex>& data,bool inverse=false);
void customIRResample(std::vector<float>& data,unsigned length);
void customIRMinimumPhase(std::vector<float>& data,
                          CustomIRPreparationProfile profile=CustomIRPreparationProfile::windowsPe);
} // namespace detail
} // namespace reloaded::dsp::cab
