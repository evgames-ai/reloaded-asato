#include "RecoveredMacResampling.hpp"
#include <cmath>

namespace reloaded::dsp::amps::mac {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
std::size_t processMacResampling(const float* input,std::size_t count,float* output,
                                 ResamplingState& state) noexcept {
    if(count==0)return 0;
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
            //1269c70/78 (To),1269f64/6c (From): UCVTF then one FMADD.
            const float position=::fmaf(inverseOutputRate,float(distance),-.5f);
            float result=0.f;
            for(unsigned tap=0;tap<model.taps;++tap) {
                float coefficient=model.coefficients[tap*(model.degree+1)+model.degree];
                for(unsigned power=model.degree;power>0;--power)
                    coefficient=::fmaf(coefficient,position,model.coefficients[tap*(model.degree+1)+power-1]);
                // Keep the observed history/coefficient operand order.
                result=::fmaf(state.history[tap],coefficient,result);
            }
            output[written++]=result;
        }
        state.phase=accumulated-generated*model.inputRate;
    }
    return written;
}
}
