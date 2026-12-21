#include "ModMonoCase.hpp"
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::mod;
using reloaded::dsp::mod::reference::MonoCase;
int main(int argc,char**argv){
    if(argc!=4)return 1;std::ofstream out(argv[1],std::ios::binary);
    const unsigned count=unsigned(std::stoul(argv[2]));std::uint32_t seed=std::uint32_t(std::stoul(argv[3]));
    const auto rnd=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed>>8)*0x1p-24f;};
    static constexpr unsigned lengths[]{0,1,2,8,32,128,256};
    static constexpr float rates[]{32000,44100,48000,88200,96000,176400,192000};
    for(unsigned n=0;n<count;++n){
        MonoCase c{};auto&s=c.state;
        ModMonoControls controls{rnd(),rnd(),float(n%3),rnd()*48.f-24.f,float((n/3)%2)};
        prepareModMono(rates[n%7],controls,s);c.blocks=lengths[n%7];
        c.modeAt=n%4?std::uint32_t(rnd()*16.f):0xffffffff;c.modeAgainAt=n%5==0?c.modeAt+1:0xffffffff;
        c.bypassAt=n%4?std::uint32_t(rnd()*16.f):0xffffffff;c.bypassAgainAt=n%5==0?c.bypassAt+1:0xffffffff;
        c.mode=float((n+1)%3);c.bypass=1.f-controls.bypass;
        s.alignmentPath=(n/6)%2;
        for(auto*r:{&s.modelAlignment,&s.bypassAlignment}){
            r->delaySamples=std::uint32_t(rnd()*128.f);r->writeIndex=std::uint32_t(rnd()*128.f)&127;
            for(auto&v:r->samples)v=(rnd()-.5f)*.1f;
        }
        s.tremolo.voice.phase=rnd();s.tremolo.voice.output=rnd();s.tremolo.voice.slew.current=rnd();
        s.tremolo.voice.slew.intermediate=rnd();s.tremolo.voice.wave.previousPhase=rnd();
        if(n%3==0)setModTremoloIntensity(rnd(),s.tremolo);
        if(n%3==1)setModMonoParameter(ModMonoParameter::outputDb,rnd()*48.f-24.f,s);
        advanceModMonoParameters(s);
        s.chorus.oscillator.phase=rnd();
        for(auto&v:s.chorus.ring)v=(rnd()-.5f)*.02f;
        for(unsigned i=0;i<32;++i)c.samples[i]=n%5==0?0.f:n%5==1?(i==0?.25f:0.f):(rnd()-.5f)*.4f;
        out.write(reinterpret_cast<const char*>(&c),sizeof(c));
    }
    std::cout<<"{\"packet_bytes\":"<<sizeof(MonoCase)<<",\"state_bytes\":"<<sizeof(ModMonoState)<<"}\n";
}
