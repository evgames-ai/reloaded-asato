#include "RecoveredProtein.hpp"
#include "RecoveredDrive1981.hpp" // same original SIMD tanh 142191950
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::drives {
namespace {
#include "ProteinTables.inc"
}

const ProteinWeights& recoveredProteinWeights() noexcept {
    static_assert(sizeof(ProteinWeights)==sizeof(proteinWords));
    static const ProteinWeights weights=[] {
        ProteinWeights result;
        std::memcpy(&result,proteinWords,sizeof(result));
        return result;
    }();
    return weights;
}

void evaluateProteinConditioner(const float* parameters,
                                const ProteinConditionerWeights& weights,
                                float* output32) noexcept {
    std::array<float,32> hidden;
    for(unsigned output=0;output<32;++output) {
        const float product0=parameters[0]*weights.dense[output*2];
        const float sum0=product0+weights.denseBias[output];
        const float product1=weights.dense[output*2+1]*parameters[1];
        hidden[output]=driveConditionerTanh(product1+sum0);
    }
    for(unsigned layer=0;layer<2;++layer) {
        std::array<float,32> next;
        for(unsigned output=0;output<32;++output) {
            float sum=weights.denseBias[(layer+1)*32+output];
            for(unsigned input=0;input<32;++input) {
                const float product=weights.dense[64+layer*1024+output*32+input]*hidden[input];
                sum=product+sum;
            }
            next[output]=driveConditionerTanh(sum);
        }
        hidden=next;
    }
    std::memcpy(output32,hidden.data(),sizeof(hidden));
}

void updateProteinTargets(const float* conditioning,const ProteinConditionerWeights& weights,
                          RecurrentState& state) noexcept {
    state.targetScale=weights.baseScale;
    state.targetBias=weights.baseBias;
    for(unsigned layer=0;layer<3;++layer)
        for(unsigned input=0;input<32;++input)
            for(unsigned output=0;output<48;++output) {
                const auto index=(layer*32+input)*48+output;
                const auto destination=layer*48+output;
                const float scaleProduct=conditioning[input]*weights.projectionScale[index];
                state.targetScale[destination]=scaleProduct+state.targetScale[destination];
                const float biasProduct=conditioning[input]*weights.projectionBias[index];
                state.targetBias[destination]=biasProduct+state.targetBias[destination];
            }
}

void conditionProteinNetwork(float tone,float gain,RecurrentState& state) noexcept {
    const auto& weights=recoveredProteinWeights();
    const float parameters[]{tone,gain};
    std::array<float,32> conditioning;
    evaluateProteinConditioner(parameters,weights.conditioning,conditioning.data());
    updateProteinTargets(conditioning.data(),weights.conditioning,state);
}

void prepareProteinNetwork(float tone,float gain,RecurrentState& state) noexcept {
    state=RecurrentState{};
    // Source reset copies 24 zero cells at145925a70 and clears running vectors.
    conditionProteinNetwork(tone,gain,state);
}
} // namespace reloaded::dsp::drives
