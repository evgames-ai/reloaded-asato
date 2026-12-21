#include "RecoveredMacLeadPath0Active.hpp"
#include <cmath>
#include <cstdint>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range{std::uintptr_t begin,end;};
bool range(const void* pointer,std::size_t bytes,Range& output) noexcept {
    const auto value=reinterpret_cast<std::uintptr_t>(pointer);
    if(!value||value>UINTPTR_MAX-bytes)return false;
    output={value,value+bytes};return true;
}
bool overlaps(Range a,Range b) noexcept{return a.begin<b.end&&b.begin<a.end;}
bool finite(const GainState& gain) noexcept {
    return std::isfinite(gain.current)&&std::isfinite(gain.target)&&std::isfinite(gain.remainingSamples);
}
}
bool processLeadPath0ActiveBlock32(const float* input,float* output,
    const LeadPath0FrontControlValues& front,const LeadPath0BackControlValues& back,
    LeadPath0ActiveLevels levels,const LeadFrontModelData& frontModel,
    const LeadBackModelData& backModel,LeadPath0ActiveState& state) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if((reinterpret_cast<std::uintptr_t>(input)|reinterpret_cast<std::uintptr_t>(output))&3u)return false;
    std::array<Range,7> regions{};
    if(!range(input,128,regions[0])||!range(output,128,regions[1])
       ||!range(&front,sizeof(front),regions[2])||!range(&back,sizeof(back),regions[3])
       ||!range(&frontModel,sizeof(frontModel),regions[4])||!range(&backModel,sizeof(backModel),regions[5])
       ||!range(&state,sizeof(state),regions[6]))return false;
    for(unsigned i=0;i<regions.size();++i)for(unsigned j=i+1;j<regions.size();++j){
        if(i==0&&j==1&&input==output)continue;
        if(overlaps(regions[i],regions[j]))return false;
    }
    if(!std::isfinite(levels.inputLinear)||!std::isfinite(levels.outputLinear)
       ||!std::isfinite(front.postGain)||!std::isfinite(back.preGain)||!std::isfinite(back.postGain)
       ||!finite(state.outputGain)||!finite(state.polarityGain))return false;
    for(float current:back.raw)if(!std::isfinite(current))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(input[i]))return false;
    LeadPath0FrontInputFrame assembled;
    // Preflight local assembly so a category/embedding rejection cannot leave
    // partially written audio/state. Finite active model/state/intermediate
    // arithmetic remains the caller's precondition, not a late error path.
    if(!assembleLeadPath0FrontInputs(front,frontModel,assembled))return false;
    for(float current:assembled.inputs)if(!std::isfinite(current))return false;

    for(unsigned i=0;i<32;++i)output[i]=input[i]*levels.inputLinear;
    state.frontFrame=assembled;
    (void)updateLeadPath0FrontCondition(state.frontFrame.inputs,frontModel,state.front);
    processLeadPath0FrontNetworkBlock32(output,output,frontModel.network,state.front.condition,state.front.recurrent);
    for(unsigned i=0;i<32;++i)output[i]=output[i]*front.postGain;
    for(unsigned i=0;i<32;++i)output[i]=output[i]*back.preGain;
    (void)updateLeadPath0BackCondition(back.raw,backModel,state.back);
    processLeadPath0BackNetworkBlock32(output,output,backModel.network,state.back.condition,state.back.recurrent);
    for(unsigned i=0;i<32;++i)output[i]=output[i]*back.postGain;
    for(unsigned i=0;i<32;++i)output[i]=output[i]*levels.outputLinear;
    processMonoGainBlock32(output,state.outputGain);
    processMonoGainBlock32(output,state.polarityGain);
    return true;
}
} // namespace reloaded::dsp::amps::mac
