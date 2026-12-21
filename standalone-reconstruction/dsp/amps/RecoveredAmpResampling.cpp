#include "RecoveredAmpResampling.hpp"

namespace reloaded::dsp::amps {
namespace {
#include "AmpResamplingModels.inc"
}
bool prepareAmpResampling(std::uint32_t hostRate,ResamplingDirection direction,ResamplingState& state) noexcept {
    constexpr std::uint32_t rates[]{32000,44100,48000,88200,96000,176400,192000};
    if(static_cast<unsigned>(direction)>1)return false;
    for(unsigned i=0;i<7;++i)if(rates[i]==hostRate) {
        state=ResamplingState{};state.modelIndex=i+7u*static_cast<unsigned>(direction);return true;
    }
    return false;
}
const ResamplingModel& ampResamplingModel(const ResamplingState& state) noexcept {return resamplingModels[state.modelIndex];}
std::size_t ampResamplingOutputCount(std::size_t count,const ResamplingState& state) noexcept {
    const auto& model=ampResamplingModel(state);
    return (std::uint64_t(count)*model.outputRate+state.phase)/model.inputRate;
}
std::size_t processAmpResampling(const float* input,std::size_t count,float* output,ResamplingState& state) noexcept {
    const auto& model=ampResamplingModel(state);
    const float inverseOutputRate=1.f/float(model.outputRate);
    std::size_t written=0;
    for(std::size_t sample=0;sample<count;++sample) {
        for(unsigned tap=model.taps-1;tap>0;--tap)state.history[tap]=state.history[tap-1];
        state.history[0]=input[sample];
        const std::uint32_t accumulated=state.phase+model.outputRate;
        std::uint32_t generated=0;
        while(accumulated-generated*model.inputRate>=model.inputRate) {
            ++generated;
            const std::uint32_t distance=generated*model.inputRate-state.phase;
            const float position=float(distance)*inverseOutputRate-.5f;
            float result=0.f;
            for(unsigned tap=0;tap<model.taps;++tap) {
                float coefficient=model.coefficients[tap*(model.degree+1)+model.degree];
                for(unsigned power=model.degree;power>0;--power)
                    coefficient=coefficient*position+model.coefficients[tap*(model.degree+1)+power-1];
                result=result+coefficient*state.history[tap];
            }
            output[written++]=result;
        }
        state.phase=accumulated-generated*model.inputRate;
    }
    return written;
}
std::uint32_t ampResamplingHostPreload(std::uint32_t hostRate) noexcept {
    const auto frames=static_cast<std::uint32_t>((std::uint64_t(hostRate)*32u+47999u)/48000u);
    return frames<32u?32u:frames;
}
std::uint32_t ampResamplingFilterDelayHostFrames(std::uint32_t hostRate) noexcept {
    switch(hostRate) {
        case 32000:return 5;
        case 44100:return 10;
        case 48000:return 4;
        case 88200:return 17;
        case 96000:return 15;
        case 176400:return 29;
        case 192000:return 31;
        default:return 0;
    }
}
std::uint32_t ampResamplingReportedLatency(std::uint32_t hostRate,std::uint32_t graphLatency48k) noexcept {
    const auto graph=static_cast<std::uint32_t>((std::uint64_t(graphLatency48k)*hostRate+24000u)/48000u);
    return ampResamplingHostPreload(hostRate)+ampResamplingFilterDelayHostFrames(hostRate)+graph;
}
}
