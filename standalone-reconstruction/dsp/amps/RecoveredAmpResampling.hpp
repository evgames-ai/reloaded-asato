#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
namespace reloaded::dsp::amps {
// These are the product's global engine resamplers, recovered while tracing
// the amp rate. They are not extra filters designed for the reconstructed amp.
enum class ResamplingDirection : std::uint32_t {toInternal48k=0,fromInternal48k=1};
struct ResamplingModel {
    std::uint32_t inputRate,outputRate,taps,degree;
    std::array<float,144> coefficients;
    float declaredDelay;
};
struct ResamplingState {
    std::array<float,24> history {};
    std::uint32_t modelIndex=2,phase=0;
};
// Exact native coefficient sets exist for32/44.1/48/88.2/96/176.4/192k.
// Failure preserves state. Third constructor argument is0, including at48k.
bool prepareAmpResampling(std::uint32_t hostRate,ResamplingDirection,ResamplingState&) noexcept;
const ResamplingModel& ampResamplingModel(const ResamplingState&) noexcept;
std::size_t ampResamplingOutputCount(std::size_t inputCount,const ResamplingState&) noexcept;
// Caller provides the count above as writable output capacity. Buffers must
// be disjoint; modelIndex<14,phase<inputRate. Preserves phase across calls.
std::size_t processAmpResampling(const float* input,std::size_t inputCount,float* output,ResamplingState&) noexcept;
// Wrapper565000/565ff0/566070 metadata for the seven supported rates, native
// constructor flag0. Reported latency includes the output FIFO's zero preload.
std::uint32_t ampResamplingHostPreload(std::uint32_t hostRate) noexcept;
std::uint32_t ampResamplingFilterDelayHostFrames(std::uint32_t hostRate) noexcept;
std::uint32_t ampResamplingReportedLatency(std::uint32_t hostRate,std::uint32_t graphLatency48k=0) noexcept;
}
