#include "ClockedChorusReferenceCase.hpp"
#include <cmath>
#include <fstream>
#include <iostream>
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::clocked_reference;
int main(int argc,char** argv){try{
    if(argc!=4)throw std::runtime_error("Usage: generator corpus count seed");
    const auto count=unsigned(std::stoul(argv[2]));auto seed=std::uint32_t(std::stoul(argv[3]));
    const auto next=[&](){seed^=seed<<13;seed^=seed>>17;seed^=seed<<5;return seed;};
    const auto uniform=[&](){return float(next()>>8)*0x1p-24f;};
    std::ofstream out(argv[1],std::ios::binary);std::uint64_t snapshots=0;
    constexpr unsigned blocks[]{1,2,8,17,32,64};
    for(unsigned n=0;n<count;++n){
        Case c{};c.id=n;c.scenario=n%12;c.blocks=blocks[(n/12)%6];c.seed=seed;
        auto& s=c.chorus;prepareModChorus(48000.f,uniform(),uniform(),uniform()*36.f-24.f,(n/2)%2,s);
        s.algorithm=(n/4)%2;s.oscillator.phase=uniform();s.oscillator.reportedPhase=uniform();
        s.oscillator.blend=uniform();
        s.delay.feedback=(uniform()-.5f)*.4f;
        for(auto& v:s.delay.history)v=(uniform()-.5f)*.02f;
        for(auto& v:s.delay.cursors)v=next()&4095;
        if(n%3)for(auto& v:s.ring)v=(uniform()-.5f)*.02f;
        for(auto* f:{&s.highpass,&s.highShelf,&s.inputLowpass,&s.outputLowpass})for(auto& v:f->history)v=(uniform()-.5f)*.005f;
        prepareModClock(c.clock,48000.f,s.frequency);auto& clock=c.clock;
        clock.phase=s.oscillator.phase;clock.phaseOffset=(uniform()-.5f)*2.f;
        clock.timer.baseTicks=std::int64_t(next()%2000001)-1000000;
        clock.timer.baseFrames=std::int64_t(next()%2000001)-1000000;
        clock.seekOriginTicks=std::int64_t(next()%2000001)-1000000;
        clock.timer.offsetFrames=c.scenario==8||c.scenario==11?0x00ffffe0:int(next()%10001)*32;
        clock.timer.tempoDirty=n%3==0;
        // Public note6 is private note13, period48000. A small private-sync
        // cohort uses only the already qualified private note table.
        if(c.scenario==10){clock.synced=1;setModClockNoteIndex(clock,(n/12)%21);}
        s.clockSamples=std::uint32_t(clock.timer.offsetFrames);s.oscillator.increment=clock.increment;
        const float startRate=s.nativeRate,startIntensity=s.intensity;
        const double startSeconds=(double(int(next()%2000001)-1000000))*.0001;
        for(unsigned b=0;b<c.blocks;++b){
            auto& e=c.steps[b];e.marker=(c.scenario<<16)|b;e.nativeRate=startRate;e.intensity=startIntensity;
            e.hasContext=c.scenario==0?0:c.scenario==9?unsigned(b%3!=0):1;
            e.source.playing=c.scenario==1?0:std::uint8_t(c.scenario%2);
            e.source.resync=std::uint8_t((c.scenario==3||c.scenario==4)&&b==0);
            if(c.scenario==5||c.scenario==7||c.scenario==10||c.scenario==11)e.source.resync=std::uint8_t(b%5==0);
            e.source.bpm=c.scenario==6||c.scenario==7||c.scenario==10?(b%7<3?90.:120.):120.;
            e.source.seconds=startSeconds+double(b)*32./48000.;
            if(c.scenario==3)e.source.seconds=2.125+double(b)*32./48000.;
            if(c.scenario==4)e.source.seconds=-2.125+double(b)*32./48000.;
            e.source.quarterTicks=std::int64_t(std::round(e.source.seconds*e.source.bpm/60.*48000.));
            if(c.scenario==5||c.scenario==11){e.source.seconds+=(b%2?-.375:.625);e.source.quarterTicks+=(b%2?-120000:72000);}
            if(c.scenario==7||c.scenario==9||c.scenario==11){e.nativeRate=b%4==0?0.f:b%4==1?1.f:b%4==2?.1f:.9f;e.intensity=b%3==0?.1f:b%3==1?.6f:.95f;}
            for(unsigned i=0;i<32;++i){const auto frame=b*32+i;
                e.audio[i]=n%4==0?0.f:n%4==1?(frame==0?.25f:0.f):n%4==2?.15f*std::sin(float(frame)*.071f):(uniform()-.5f)*.5f;
            }
        }
        out.write(reinterpret_cast<const char*>(&c),sizeof(c));snapshots+=c.blocks;
    }
    if(!out)throw std::runtime_error("Corpus write failure");
    std::cout<<"{\"cases\":"<<count<<",\"case_bytes\":"<<sizeof(Case)<<",\"snapshot_bytes\":"<<snapshotBytes<<",\"snapshots\":"<<snapshots<<",\"seed_end\":"<<seed<<"}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
