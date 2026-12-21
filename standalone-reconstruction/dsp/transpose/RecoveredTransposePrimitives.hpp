#pragma once
#include <array>
#include <cstdint>
#include <cstddef>
namespace reloaded::dsp::transpose {
struct TransposeFilterStage {
    float b0=0,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0,reserved0=0,reserved1=0;
};
struct TransposeFilterBank {
    std::uint32_t reserved=0;
    std::array<TransposeFilterStage,4> stages;
    std::array<float,4> roots;
};
struct TransposeDetector {
    std::array<std::uint8_t,1024> signs{};
    std::array<std::int32_t,289> differences{};
    std::array<float,8> incoming{};
    std::uint32_t signWord=0,incomingCount=0;
    float confidence=0.f;
    std::uint32_t selectedLag=1,periodSamples=1;
    float periodFraction=0.f;
};
struct TransposeGrainReader {
    std::uint32_t remaining=0;
    float inverseLength=1.f;
    const float* ring=nullptr;
    std::uint32_t ringSize=8192,readIndex=127;
    float readFraction=0.f;
    std::uint32_t capturedPeriod=1;
    float capturedFraction=0.f;
    std::uint32_t backwards=0,speedInteger=1;
    float speedFraction=0.f,desiredRatio=1.f;
};
static_assert(sizeof(TransposeFilterBank)==0xa4&&sizeof(TransposeDetector)==0x8bc);
static_assert(sizeof(TransposeGrainReader)==0x38&&offsetof(TransposeGrainReader,desiredRatio)==0x30);
// Source628cb0 and628a60. Exactly32 writable floats; no allocation.
void prepareTransposeFilterBank(TransposeFilterBank&) noexcept;
void processTransposeFilterBank32(float* samples,TransposeFilterBank&) noexcept;
// Source628530: consumes8 sign samples already present in incoming. History
// and integer Hamming-score updates, parabolic lag interpolation. Caller
// retains source incomingCount scheduling (two32-frame blocks per invocation).
void processTransposeDetector(TransposeDetector&) noexcept;
// Source14218df10/14218de70. Ring size8192, indices within ring; source period
// 1..2400 and finite fraction0..1. Reader pointers must be rebound after copy.
float readTransposeGrain(TransposeGrainReader&,std::uint32_t writeIndex,
                        std::uint32_t period,float periodFraction) noexcept;
} // namespace reloaded::dsp::transpose
