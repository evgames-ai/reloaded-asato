#include "RecoveredMacLeadPath1BackConditioner.hpp"
#include "RecoveredMacLeadPath1ProjectionReset.hpp"
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadPath1BackConditioner requires Apple ARM64 and libSystem tanhf.
#endif
namespace reloaded::dsp::amps::mac {
bool updateLeadPath1BackCondition(const LeadPath1BackInputs& raw,
    const LeadAlternateBackModelData& model,LeadAlternateState& state)noexcept{
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    for(float f:raw)if(!std::isfinite(f))return false;
    auto& s=state.hyperScratch;
    for(unsigned o=0;o<32;++o){
        float acc=model.hyperBias[o];
        for(unsigned i=0;i<4;++i)acc=std::fma(raw[i],model.hyperWeights[o*4+i],acc);
        s[32+o]=acc;
    }
    for(unsigned o=0;o<32;++o)s[o]=::tanhf(s[32+o]);
    for(unsigned layer=0;layer<2;++layer){
        for(unsigned o=0;o<32;++o){
            float acc=model.hyperBias[(layer+1)*32+o];
            for(unsigned i=0;i<32;++i)acc=std::fma(s[i],model.hyperWeights[128+layer*1024+o*32+i],acc);
            s[32+o]=acc;
        }
        for(unsigned o=0;o<32;++o)s[o]=::tanhf(s[32+o]);
    }
    std::memcpy(state.features.data(),s.data(),128);
    projectLeadPath1Features(leadPath1Projection(model),state.features,state.recurrent);
    return true;
}
} // namespace reloaded::dsp::amps::mac
