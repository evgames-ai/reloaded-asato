#pragma once
// Private reviewed-byte oracle storage binding; never included by production DSP.
#include "RecoveredProteinActive.hpp"
#include <cstring>

namespace reloaded::dsp::drives::oracle {
class ProteinActiveReferenceState {
    alignas(64) std::array<std::uint8_t,0x7a8> ownedStorage {};
    std::uint8_t* object = ownedStorage.data();
    alignas(32) std::array<float,64> scratch {},conditionerScratch {};
    template<typename T>void put(unsigned offset,const T& value) {
        std::memcpy(object+offset,&value,sizeof(value));
    }
    template<typename T>void get(unsigned offset,T& value)const {
        std::memcpy(&value,object+offset,sizeof(value));
    }
    void gain(unsigned offset,const GainState& state) {
        put(offset,GainTiming{48000.f,20.f});put(offset+8,state);
    }
public:
    explicit ProteinActiveReferenceState(ProteinActiveState& state, std::uint8_t* destination = nullptr) {
        if(destination!=nullptr)object=destination;
        const auto& weights=recoveredProteinWeights();
        const auto pointer=[&](unsigned offset,const void* value){put(0x5e8+offset,value);};
        pointer(0x98,weights.recurrent.input.data());
        pointer(0xa0,weights.recurrent.recurrentFirst.data());
        pointer(0xa8,weights.recurrent.inputHigher.data());
        pointer(0xb0,weights.recurrent.recurrentHigher.data());
        pointer(0xb8,weights.recurrent.output.data());
        pointer(0xc0,weights.recurrent.biases.data());put(0x5e8+0xc8,weights.recurrent.outputBias);
        pointer(0xd0,weights.conditioning.projectionScale.data());
        pointer(0xd8,weights.conditioning.baseScale.data());
        pointer(0xe0,weights.conditioning.projectionBias.data());
        pointer(0xe8,weights.conditioning.baseBias.data());
        pointer(0xf0,state.recurrent.targetScale.data());
        pointer(0xf8,state.recurrent.targetBias.data());
        pointer(0x100,state.recurrent.scale.data());pointer(0x108,state.recurrent.bias.data());
        pointer(0x110,state.recurrent.hidden.data());pointer(0x118,scratch.data());
        pointer(0x120,weights.conditioning.dense.data());
        pointer(0x128,weights.conditioning.denseBias.data());pointer(0x130,conditionerScratch.data());
        put(0x5e8+0x138,state.tone);put(0x5e8+0x13c,state.gain);
        gain(0x5c0,state.volumeMagnitude);gain(0x5d4,state.volumePolarity);
        for(unsigned i=0;i<3;++i) {
            const auto base=0x48+i*0x1a8;
            put(base+0x154,state.filters[i].linearGain);
            put(base+0x158,state.filters[i].biquad);
            gain(base+0x17c,state.filters[i].postGain);
        }
        put(0x40,state.outputGain);
    }
    void process(float* samples) {
        using Function=void(__attribute__((ms_abi)) *)(void*,float**);
        float* audio[]{samples};reinterpret_cast<Function>(0x140587140)(object,audio);
    }
    void exportState(ProteinActiveState& state)const {
        get(0x5e8+0x138,state.tone);get(0x5e8+0x13c,state.gain);
        get(0x5c8,state.volumeMagnitude);get(0x5dc,state.volumePolarity);
        for(unsigned i=0;i<3;++i) {
            const auto base=0x48+i*0x1a8;
            get(base+0x154,state.filters[i].linearGain);
            get(base+0x158,state.filters[i].biquad);get(base+0x184,state.filters[i].postGain);
        }
    }
};
}
