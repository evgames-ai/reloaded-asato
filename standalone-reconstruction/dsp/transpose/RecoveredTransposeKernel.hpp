#pragma once
#include "RecoveredTransposePrimitives.hpp"
namespace reloaded::dsp::transpose {
struct TransposeKernelState {
    std::array<float,8192> ring{};
    std::uint32_t writeIndex=8191,reserved=0;
    TransposeGrainReader reader;
    TransposeFilterBank filters;
    std::array<float,32> filtered{};
    std::array<float,4> decimated{};
    TransposeDetector detector;
    std::uint32_t periodCache=2048;float fractionCache=0.f;
    std::uint32_t processingPeriod=1;float processingFraction=0.f;
    float semitones=0.f,cents=0.f,ratio=1.f,blend=1.f;
    std::array<float,32> original{};
};
static_assert(sizeof(TransposeKernelState)==0x8ad0);
static_assert(offsetof(TransposeKernelState,reader)==0x8008&&offsetof(TransposeKernelState,filters)==0x8040);
static_assert(offsetof(TransposeKernelState,detector)==0x8174&&offsetof(TransposeKernelState,semitones)==0x8a40);
// Source14218a410: clear rings/filter/detector histories, preserve the source's
// unspecified fields and ratio/blend. Rebind also after moving/copying state.
void bindTransposeKernelStorage(TransposeKernelState&)noexcept;
void resetTransposeKernel(TransposeKernelState&)noexcept;
// Native fresh ownership around the recovered reset + source5fe480 callback.
// Qualified graph rate48k, semitones[-12,12]. No generic module bypass here.
bool prepareTransposeKernel48k(TransposeKernelState&,float semitones=0.f)noexcept;
bool setTransposeKernelSemitones(TransposeKernelState&,float semitones)noexcept;
// Source14218a5d0, exactly32 samples mono, in-place, no allocation. The active
// kernel is distinct from the outer module's zero-semitone dry/wet transition.
void processTransposeKernel32(float* samples,TransposeKernelState&)noexcept;
} // namespace reloaded::dsp::transpose
