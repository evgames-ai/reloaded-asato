#include "RecoveredStar.hpp"
#include "RecoveredD30.hpp"
#include "RecoveredAmpPower.hpp"
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps {
namespace {
#include "StarModelData.inc"
float fromBits(std::uint32_t word) noexcept {
    float result; std::memcpy(&result,&word,4); return result;
}
}
const StarModelData& starModelData() noexcept { return modelData; }
float starGainControl(float value) noexcept {
    if (value <= .2f) return ((.2f-.1f)/(.2f-0.f))*(value-0.f)+.1f;
    if (value <= 1.f) return ((1.f-.2f)/(1.f-.2f))*(value-.2f)+.2f;
    return 1.f;
}
std::array<float,7> StarControls::networkOrder() const noexcept {
    return {{starGainControl(gain),treble,middle,bass,presence,master,mode}};
}
void updateStarCondition(const std::array<float,7>& controls, const StarModelData& model,
                          StarNeuralState& state) noexcept {
    auto& scratch = state.hyperScratch;
    for (unsigned neuron=0; neuron<32; ++neuron) {
        float result = model.hyperBias[neuron];
        for (unsigned input=0; input<7; ++input)
            result += model.hyperWeights[neuron*7+input]*controls[input];
        scratch[32+neuron]=result;
    }
    for (unsigned neuron=0; neuron<32; ++neuron)
        scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    for (unsigned layer=0; layer<2; ++layer) {
        for (unsigned neuron=0; neuron<32; ++neuron) {
            float result=model.hyperBias[(layer+1)*32+neuron];
            for (unsigned input=0; input<32; ++input)
                result += model.hyperWeights[224+layer*1024+neuron*32+input]*scratch[input];
            scratch[32+neuron]=result;
        }
        for (unsigned neuron=0; neuron<32; ++neuron)
            scratch[neuron]=conditionerTanh(scratch[32+neuron]);
    }
    for (unsigned neuron=0; neuron<32; ++neuron) state.features[neuron]=scratch[neuron];
    state.condition.targetScale=model.scaleBias;
    state.condition.targetOffset=model.offsetBias;
    for (unsigned layer=0; layer<3; ++layer)
        for (unsigned feature=0; feature<32; ++feature)
            for (unsigned output=0; output<96; ++output) {
                const auto i=layer*3072+feature*96+output, j=layer*96+output;
                state.condition.targetScale[j] += state.features[feature]*model.scaleMatrix[i];
                state.condition.targetOffset[j] += state.features[feature]*model.offsetMatrix[i];
            }
}
void prepareStarNeural(const std::array<float,7>& controls, StarNeuralState& state) noexcept {
    state=StarNeuralState {};
    state.recurrent.hidden=modelData.initialHidden;
    updateStarCondition(controls,modelData,state);
}
void processStarNeuralBlock32(const float* input,float* output,StarNeuralState& state) noexcept {
    processNetworkBlock32(input,output,modelData.network,state.condition,state.recurrent);
}
float starCompensationDecibels(float value) noexcept {
    constexpr std::uint32_t xs[] {0,0x3dcccccd,0x3e4ccccd,0x3e99999a,0x3ecccccd,
        0x3f000000,0x3f19999a,0x3f333333,0x3f4ccccd,0x3f666666,0x3f800000};
    constexpr std::uint32_t ys[] {0xc2895c29,0xc1e8e148,0xc15051ec,0xc0e4cccd,
        0xc08d1eb8,0xc04a3d71,0xc01ccccd,0xbfa51eb8,0xbf0a3d71,0xbd23d70a,0};
    for (unsigned i=1; i<11; ++i) {
        const float right=fromBits(xs[i]);
        if (value<=right) {
            const float left=fromBits(xs[i-1]),lo=fromBits(ys[i-1]),hi=fromBits(ys[i]);
            return ((hi-lo)/(right-left))*(value-left)+lo;
        }
    }
    return 0.f;
}
void setStarMonoControls(const StarControls& controls,StarMonoState& state) noexcept {
    state.controls=controls.networkOrder();
    state.compensationGain=pow10ForAudio(starCompensationDecibels(controls.master)*.05f);
}
void setStarMonoOutputDecibels(float decibels,StarMonoState& state) noexcept {
    setGainTarget(state.outputGain,state.outputTiming,pow10ForAudio(decibels*.05f));
}
void prepareStarMono(float sampleRate,const StarControls& controls,float outputDecibels,StarMonoState& state) noexcept {
    state=StarMonoState {};
    state.outputTiming.sampleRate=state.polarityTiming.sampleRate=sampleRate;
    setStarMonoControls(controls,state);
    prepareStarNeural(state.controls,state.neural);
    state.outputGain=state.polarityGain={0.f,0.f,0.f};
    setStarMonoOutputDecibels(outputDecibels,state);
    setGainTarget(state.polarityGain,state.polarityTiming,1.f);
    resetGainToTarget(state.outputGain); resetGainToTarget(state.polarityGain);
}
void processStarMonoBlock32(float* samples,StarMonoState& state) noexcept {
    processRingDelayBlock32(samples,state.alignment);
    const float inputGain=pow10ForAudio(fromBits(0xbee66667));
    for (unsigned i=0;i<32;++i) samples[i]=inputGain*samples[i];
    updateStarCondition(state.controls,modelData,state.neural);
    processStarNeuralBlock32(samples,samples,state.neural);
    for (unsigned i=0;i<32;++i) samples[i]=state.compensationGain*samples[i];
    const float outputGain=pow10ForAudio(fromBits(0x3e19999a));
    for (unsigned i=0;i<32;++i) samples[i]=outputGain*samples[i];
    processGainBlock32(samples,state.outputGain); processGainBlock32(samples,state.polarityGain);
    for (unsigned i=0;i<32;++i) samples[i]=((0.f+samples[i])+0.f)+0.f;
}
}
