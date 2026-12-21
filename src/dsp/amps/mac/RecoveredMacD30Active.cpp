#include "RecoveredMacD30Active.hpp"
#include <array>
#include <cmath>
#include <cstdint>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range {std::uintptr_t begin,end;};
bool range(const void* pointer,std::size_t bytes,Range& result) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(pointer);
    if(begin==0||begin>UINTPTR_MAX-bytes)return false;
    result={begin,begin+bytes};return true;
}
bool overlaps(const Range& a,const Range& b) noexcept {return a.begin<b.end&&b.begin<a.end;}
bool finite(const GainState& gain) noexcept {
    return std::isfinite(gain.current)&&std::isfinite(gain.target)&&std::isfinite(gain.remainingSamples);
}
}

bool processD30ActiveBlock32(const float* input,float* output,
    const D30NativeControls& rawCurrent,D30ActiveLevels levels,
    const D30ModelData& model,D30State& neural,
    GainState& outputGain,GainState& polarityGain) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if((reinterpret_cast<std::uintptr_t>(input)|reinterpret_cast<std::uintptr_t>(output))&3u)return false;
    std::array<Range,7> regions{};
    if(!range(input,128,regions[0])||!range(output,128,regions[1])
       ||!range(&rawCurrent,sizeof(rawCurrent),regions[2])||!range(&model,sizeof(model),regions[3])
       ||!range(&neural,sizeof(neural),regions[4])||!range(&outputGain,sizeof(outputGain),regions[5])
       ||!range(&polarityGain,sizeof(polarityGain),regions[6]))return false;
    for(unsigned i=0;i<regions.size();++i)for(unsigned j=i+1;j<regions.size();++j) {
        if(i==0&&j==1&&input==output)continue;
        if(overlaps(regions[i],regions[j]))return false;
    }
    if(!std::isfinite(levels.inputLinear)||!std::isfinite(levels.compensationLinear)
       ||!std::isfinite(levels.outputLinear)||!finite(outputGain)||!finite(polarityGain))return false;
    for(float value:rawCurrent)if(!std::isfinite(value))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(input[i]))return false;

    for(unsigned i=0;i<32;++i)output[i]=input[i]*levels.inputLinear;
    // Raw4 guards above satisfy the conditioner's rejection guard. A prepared
    // model/state with finite arithmetic remains an explicit precondition.
    (void)::reloaded::dsp::amps::mac::processD30ConditionedCoreBlock32(
        rawCurrent,model,neural,output,output);
    for(unsigned i=0;i<32;++i)output[i]=output[i]*levels.compensationLinear;
    for(unsigned i=0;i<32;++i)output[i]=output[i]*levels.outputLinear;
    ::reloaded::dsp::amps::mac::processMonoGainBlock32(output,outputGain);
    ::reloaded::dsp::amps::mac::processMonoGainBlock32(output,polarityGain);
    return true;
}
} // namespace reloaded::dsp::amps::mac
