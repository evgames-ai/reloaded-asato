#include "CompAutomationCase.hpp"
#include <cmath>
#include <cstring>
#include <iostream>

using namespace reloaded::dsp;
using namespace reloaded::dsp::compressor;
using reloaded::oracle::comp_reference::AutomationCase;
#include "CompMonoGolden.inc"
static unsigned checks=0;
static bool check(bool condition,const char* message){
    ++checks;if(!condition)std::cerr<<"FAIL: "<<message<<'\n';return condition;
}
template<std::size_t N>bool frozen(const std::array<std::uint32_t,N>& input,
    const std::array<std::uint32_t,N>& expected){
    static_assert(N*4==sizeof(AutomationCase));AutomationCase c;std::memcpy(&c,input.data(),sizeof(c));
    CompMonoState prepared;prepareCompMono(c.state.fadeTiming.sampleRate,c.state.controls,prepared);
    bool pass=check(std::memcmp(&prepared,&c.state,sizeof(prepared))==0,"prepared state frozen from oracle input");
    for(unsigned block=0;block<c.blocks;++block){
        for(unsigned i=0;i<c.eventCount;++i)if(c.events[i].block==block)
            setCompMonoParameter(static_cast<CompMonoParameter>(c.events[i].id),c.events[i].value,c.state);
        processCompMonoBlock32(c.samples.data(),c.state);
    }
    const auto* bytes=reinterpret_cast<const std::uint8_t*>(&c);
    for(unsigned i=0;i<N;++i)pass&=check(std::memcmp(bytes+i*4,expected.data()+i,4)==0,"original complete final packet");
    return pass;
}
int main(){
    bool pass=frozen(compMonoInput0,compMonoOutput0)&frozen(compMonoInput1,compMonoOutput1);
    CompMonoState s;prepareCompMono(48000.f,{},s);
    const CompMonoControls nondefault{.23f,.34f,.45f,.56f,1.f};
    CompMonoState external;prepareCompMono(44100.f,nondefault,external);
    s.controls=nondefault;prepareCompMono(44100.f,s.controls,s);
    pass&=check(std::memcmp(&s,&external,sizeof(s))==0,"preparation retains aliased controls across reset");
    auto zeroVolume=nondefault;zeroVolume.volume=0.f;prepareCompMono(48000.f,zeroVolume,s);
    pass&=check(s.wet.tone.control==0.f&&s.wet.tone.dirty==1,"zero-volume preparation preserves native dirty flag");
    prepareCompMono(48000.f,{},s);
    pass&=check(s.toneParameter.steps==48&&s.upperGainParameter.steps==72&&s.lowerGainParameter.steps==72,"native parameter block counts");
    pass&=check(s.wet.eqBypassCurrent==1&&s.wet.filteredFade.current==0.f&&s.wet.dryFade.current==1.f,"private LP bypass default");
    setCompMonoParameter(CompMonoParameter::volume,.125f,s);
    setCompMonoParameter(CompMonoParameter::eq,1.f,s);
    advanceCompMonoParameters(s);
    pass&=check(s.toneParameter.remaining==47&&s.upperGainParameter.remaining==71,"same-block control cascade");
    for(unsigned i=1;i<48;++i)advanceCompMonoParameters(s);
    pass&=check(s.toneParameter.remaining==0&&s.toneParameter.dirty==1,"last interpolated tone block retains dirty");
    advanceCompMonoParameters(s);
    pass&=check(s.toneParameter.dirty==0&&s.toneParameter.current==.125f*.99f,"extra exact-target tone block");
    for(unsigned i=49;i<72;++i)advanceCompMonoParameters(s);
    pass&=check(s.upperGainParameter.remaining==0&&s.upperGainParameter.dirty==1,"shelf interpolation boundary");
    advanceCompMonoParameters(s);
    pass&=check(s.upperGainParameter.current==6.f&&s.lowerGainParameter.current==-6.f&&s.upperGainParameter.dirty==0,"shelf exact-target snap");

    prepareCompMono(48000.f,{},s);requestCompMonoBypass(1.f,s);
    std::array<float,32> silence{};
    for(unsigned i=0;i<74;++i)processCompMonoBlock32(silence.data(),s);
    pass&=check(s.currentPath==1&&s.compressedFade.remainingSamples==32.f,"compressed fade-out before switch");
    processCompMonoBlock32(silence.data(),s);
    pass&=check(s.currentPath==0&&s.pending==0&&s.bypassFade.remainingSamples==2400.f,"bypass switches after fade-out");
    const auto hidden=s.wet.neural.recurrent.hidden;
    for(unsigned i=0;i<75;++i)processCompMonoBlock32(silence.data(),s);
    pass&=check(s.bypassFade.current==1.f&&s.bypassFade.remainingSamples==0.f,"dry fade-in reaches unity");
    pass&=check(std::memcmp(hidden.data(),s.wet.neural.recurrent.hidden.data(),sizeof(hidden))==0,"inactive neural state remains frozen");

    for(float rate:{32000.f,44100.f,48000.f,88200.f,96000.f,176400.f,192000.f}){
        CompMonoControls controls;controls.blend=0.f;prepareCompMono(rate,controls,s);
        std::array<float,32> dry{};for(unsigned i=0;i<32;++i)dry[i]=float(int(i)-16)*.015625f;const auto before=dry;
        processCompMonoBlock32(dry.data(),s);
        pass&=check(std::memcmp(dry.data(),before.data(),sizeof(dry))==0,"zero blend preserves dry samples");
        controls.blend=1.f;controls.volume=0.f;prepareCompMono(rate,controls,s);dry=before;
        processCompMonoBlock32(dry.data(),s);
        for(float x:dry)pass&=check(x==0.f&&std::isfinite(x),"zero volume silences fully wet path");
    }
    std::cout<<"RecoveredCompMono: "<<checks<<" checks "<<(pass?"PASS":"FAIL")<<'\n';
    return pass?0:1;
}
