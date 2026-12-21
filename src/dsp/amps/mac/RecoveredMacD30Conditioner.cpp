#include "RecoveredMacD30Conditioner.hpp"
#include <arm_neon.h>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacD30Conditioner requires Apple ARM64 and normal libSystem tanhf.
#endif

namespace reloaded::dsp::amps::mac {

bool updateD30Condition(const D30NativeControls& raw,const D30ModelData& model,
                        D30State& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(float value:raw)
        if(!std::isfinite(value))return false;

    auto& scratch=state.hyperScratch;
    // 16b1464..16b1598: bias followed by slots1b8,1bc,1c0,1c4. The
    // disjoint vector path and scalar path have this same per-output chain.
    for(unsigned output=0;output<16;++output) {
        float acc=model.hyperBias[output];
        for(unsigned input=0;input<4;++input)
            acc=std::fma(raw[input],model.hyperWeights[output*4+input],acc);
        scratch[16+output]=acc;
    }
    // 16b15e0..16b16d8: normal tanhf calls, outputs0..15 in order.
    for(unsigned output=0;output<16;++output)
        scratch[output]=::tanhf(scratch[16+output]);

    // 16b17fc..16b1b8c: two16->16 layers; bias first, feature0..15
    // ascending. Scalar FMADD and gathered-vector FMLA paths agree per lane
    // for the caller's disjoint objects. No reduction/reassociation is used.
    for(unsigned layer=0;layer<2;++layer) {
        for(unsigned output=0;output<16;++output) {
            float acc=model.hyperBias[(layer+1)*16+output];
            for(unsigned input=0;input<16;++input)
                acc=std::fma(scratch[input],
                    model.hyperWeights[64+layer*256+output*16+input],acc);
            scratch[16+output]=acc;
        }
        // 16b16f4..16b17ec is traversed once for each hidden layer:32 calls.
        for(unsigned output=0;output<16;++output)
            scratch[output]=::tanhf(scratch[16+output]);
    }

    // 16b1b90..16b1c0c: publish the final16 features.
    for(unsigned feature=0;feature<16;++feature)
        state.features[feature]=scratch[feature];
    // 16b1c10..16b1c2c: original normal memcpy copies1152B for each target.
    std::memcpy(state.condition.targetScale.data(),model.scaleBias.data(),288*sizeof(float));
    std::memcpy(state.condition.targetOffset.data(),model.offsetBias.data(),288*sizeof(float));

    // 16b1c30..16b1da0: layer0,1,2; feature0..15; four adjacent outputs
    // ascending within each96-output layer. Each target keeps its own FMLA
    // accumulator across features; the current condition is never read/written.
    for(unsigned layer=0;layer<3;++layer)
        for(unsigned feature=0;feature<16;++feature) {
            const auto value=vdupq_n_f32(state.features[feature]);
            for(unsigned output=0;output<96;output+=4) {
                const auto target=layer*96+output;
                const auto weight=layer*1536+feature*96+output;
                const auto oldScale=vld1q_f32(state.condition.targetScale.data()+target);
                const auto oldOffset=vld1q_f32(state.condition.targetOffset.data()+target);
                const auto scaleWeights=vld1q_f32(model.scaleMatrix.data()+weight);
                const auto offsetWeights=vld1q_f32(model.offsetMatrix.data()+weight);
                const auto scale=vfmaq_f32(oldScale,value,scaleWeights);
                const auto offset=vfmaq_f32(oldOffset,value,offsetWeights);
                vst1q_f32(state.condition.targetScale.data()+target,scale);
                vst1q_f32(state.condition.targetOffset.data()+target,offset);
            }
        }
    return true;
}

} // namespace reloaded::dsp::amps::mac
