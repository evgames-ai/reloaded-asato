#include "FilterPair.hpp"
#include <math.h>

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
bool storage(const FilterPairPrepareState& s,
             const FilterDispatch& table,const FilterMath& math) noexcept {
    ar::AddressSpan spans[4];
    if(!ar::addressSpan(&s,sizeof(s),spans[0])
       ||!ar::addressSpan(&s.network,sizeof(s.network),spans[1])
       ||!ar::addressSpan(&table,sizeof(table),spans[2])
       ||!ar::addressSpan(&math,sizeof(math),spans[3]))return false;
    for(unsigned i=0;i<4;++i)for(unsigned j=0;j<i;++j)
        if(ar::overlap(spans[i],spans[j]))return false;
    return true;
}
}
bool prepareFilterPair(FilterPairPrepareState& s,float fs,
                       const FilterDispatch& table,const FilterMath& math) noexcept {
    if(!storage(s,table,math))return false;
    if(!ar::finite(fs)||!ar::finite(s.gainDb))return false;
    const float exponent=ar::mul(s.gainDb,ar::fromBits(0x3d4ccccdu));
    if(!ar::finite(exponent))return false;
    const float gain=::__exp10f(exponent);
    if(!ar::finite(gain))return false;
    auto& clock=s.network.outputGain;
    // The actual Fs store follows the math call and precedes the fresh target
    // compare. No scheduler/positive-timing policy is inserted here.
    clock.timing.sampleRate=fs;
    if(!ar::finite(clock.value.target))return false;
    const float difference=ar::sub(clock.value.target,gain);
    if(!ar::finite(difference))return false;
    if(std::fabs(difference)>ar::gainEpsilon)clock.value.target=gain;
    clock.value.current=clock.value.target;
    clock.value.remainingSamples=0.f;
    for(unsigned channel=0;channel<2;++channel) {
        auto& p=s.parameters[channel];p.sampleRate=fs;
        s.network.coefficients[channel].fill(0.f);
        FilterSection section{p.sampleRate,p.frequency,p.quality,p.amplitude,
                              s.network.postScale[channel],p.mode,
                              s.network.coefficients[channel],
                              {s.network.z[channel][0],s.network.z[channel][1],
                               s.extraHistory[channel][0],s.extraHistory[channel][1]}};
        const auto result=calculateSection(section,p.mode,p.frequency,p.quality,p.amplitude,
                                           s.network.postScale[channel],table,math);
        if(result==FilterResult::unsupported)return false;
        s.network.coefficients[channel]=section.coefficients;
        s.network.z[channel]={0.f,0.f};s.extraHistory[channel]={0.f,0.f};
    }
    return true;
}
bool initializeFilterNumericProjection(FilterPairPrepareState& s,
                                       const FilterDispatch& table,const FilterMath& math) noexcept {
    if(!storage(s,table,math))return false;
    s.gainDb=0.f;
    for(unsigned channel=0;channel<2;++channel) {
        s.parameters[channel]={48000.f,1000.f,.5f,1.f,0};
        s.network.postScale[channel]=1.f;s.network.coefficients[channel].fill(0.f);
        s.network.z[channel]={0.f,0.f};s.extraHistory[channel]={0.f,0.f};
        FilterSection section{48000.f,1000.f,.5f,1.f,1.f,0,{}, {}};
        if(calculateSection(section,0,1000.f,.5f,1.f,1.f,table,math)!=FilterResult::updated)return false;
        s.network.coefficients[channel]=section.coefficients;
        s.network.z[channel]={0.f,0.f};s.extraHistory[channel]={0.f,0.f};
    }
    s.network.outputGain.timing={48000.f,10.f};
    s.network.outputGain.value={0.f,0.f,0.f};return true;
}
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
