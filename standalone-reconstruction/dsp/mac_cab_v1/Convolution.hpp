#pragma once
#include "QualifiedConvolution.hpp"

namespace reloaded::dsp::experimental::mac_cab_v1 {
// Reuse the byte-identical, qualified v86 body and its OWN semantic state.
// This is deliberately distinct from legacy cab::FIRState and Source ABI.
using ConvolutionState = ::reloaded::dsp::experimental::maccab::State;
inline bool convolve32(const float* input,float* output,ConvolutionState& state) noexcept {
    return ::reloaded::dsp::experimental::maccab::processBlock32(input,output,state);
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
