#include "ModChorusCase.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::mod;
using reloaded::dsp::mod::reference::Case;
int main(int argc,char**argv){
    if(argc!=4)return 1;std::ofstream out(argv[1],std::ios::binary);
    const unsigned count=unsigned(std::stoul(argv[2]));std::uint32_t seed=std::uint32_t(std::stoul(argv[3]));
    const auto rnd=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return float(seed>>8)*0x1p-24f;};
    static constexpr unsigned lengths[]{0,1,2,8,32,128};
    static constexpr float rates[]{32000,44100,48000,88200,96000,176400,192000};
    for(unsigned n=0;n<count;++n){
        Case c{};auto&s=c.state;prepareModChorus(rates[n%7],rnd(),rnd(),rnd()*48.f-24.f,n%2,s);
        c.blocks=lengths[n%6];s.algorithm=(n/2)%2;s.clockSamples=n%17?n*32:0x00ffffe0u;
        s.oscillator.phase=rnd();s.oscillator.reportedPhase=rnd();s.oscillator.blend=rnd();
        s.oscillator.shape[1]=.1f+rnd()*5.f;s.oscillator.shape[2]=.1f+rnd()*5.f;
        const float split=.05f+rnd()*.9f;s.oscillator.shape[3]=split;
        s.oscillator.shape[4]=.5f/split;s.oscillator.shape[5]=.5f/(1.f-split);
        s.baseRamp.current=50.f+rnd()*500.f;s.depthRamp.current=10.f+rnd()*150.f;
        s.baseRamp.active=s.depthRamp.active=n%2;s.thirdRamp.active=n%2;
        s.centeredDelay=(n/4)%2;s.negativeDelay=(n/8)%2;
        s.delay.feedback=(rnd()-.5f)*.6f;
        for(auto&v:s.delay.history)v=(rnd()-.5f)*.1f;
        for(auto&v:s.delay.cursors)v=std::uint32_t(rnd()*4096.f)&4095;
        if(n%5)for(auto&v:s.ring)v=(rnd()-.5f)*.1f;
        for(auto*f:{&s.highpass,&s.highShelf,&s.inputLowpass,&s.outputLowpass})
            for(auto&v:f->history)v=(rnd()-.5f)*.02f;
        if(n%3==0){setModPairGain(rnd(),s.wet);setModPairGain(rnd(),s.dry);}
        for(unsigned i=0;i<32;++i)c.samples[i]=n%5==0?0.f:n%5==1?(i==0?.5f:0.f):rnd()-.5f;
        out.write(reinterpret_cast<const char*>(&c),sizeof(c));
    }
    std::cout<<"{\"packet_bytes\":"<<sizeof(Case)<<",\"state_bytes\":"<<sizeof(ModChorusState)<<"}\n";
}
