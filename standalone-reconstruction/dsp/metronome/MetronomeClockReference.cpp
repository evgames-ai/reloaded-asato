#include "RecoveredMetronomeClock.hpp"
#include "../ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>
#include <random>
#ifdef METRONOME_REFERENCE_X86
#include "MetronomeRegions.inc"
#endif
using namespace reloaded::dsp::metronome;
struct Packet {MetronomeClockState state;double argument;std::int64_t tickArgument,result;std::uint32_t mode,changed;};
int main(int argc,char** argv){try{
    if(argc==3&&std::string(argv[1])=="--generate"){
        std::ofstream out(argv[2],std::ios::binary);std::mt19937 random(0x4a2ed0);
        const double rates[]{8000.,16000.,22050.,32000.,44100.,48000.,88200.,96000.,176400.,192000.};
        for(unsigned i=0;i<20000;++i){Packet p{};p.mode=i%4;p.state.sampleRate=rates[i%10];p.state.samplesPerMinute=p.state.sampleRate*60.;p.state.rateScale=std::uint32_t(p.state.sampleRate*3600.);
            p.state.bpm=40.+double(random()%20000001)/100000.;p.state.tempoScale=std::uint32_t(std::round(p.state.bpm*2880000.));p.state.tempoDirty=i%7==0;
            p.state.baseFrames=std::int64_t(random()%1000001)-500000;p.state.baseTicks=std::int64_t(random()%1000001)-500000;p.state.offsetFrames=int(random()%16777216)-8388608;
            p.argument=p.mode==1?rates[random()%10]:i%13==0?p.state.bpm:double(random()%110000001)/100000.;p.tickArgument=p.state.baseTicks+std::int64_t(random()%100000001)-50000000;
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));}
        std::cout<<"{\"cases\":20000,\"packet_bytes\":"<<sizeof(Packet)<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Clock corpus malformed");
#ifdef METRONOME_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],metronomeRegions,std::size(metronomeRegions));
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t at=0;at<corpus.size();at+=sizeof(Packet)){Packet p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(p.mode>3)throw std::runtime_error("Clock mode bounds");
#ifdef METRONOME_REFERENCE_X86
        alignas(64)std::array<std::uint8_t,0x140> raw{};const auto put=[&](unsigned off,const auto& v){std::memcpy(raw.data()+off,&v,sizeof(v));};
        put(8,p.state.sampleRate);put(16,p.state.bpm);put(24,p.state.samplesPerMinute);put(32,p.state.rateScale);put(36,p.state.tempoScale);raw[40]=std::uint8_t(p.state.tempoDirty);put(48,p.state.baseTicks);put(56,p.state.baseFrames);put(64,p.state.offsetFrames);
        if(p.mode==1){using F=void(__attribute__((ms_abi)) *)(void*,double);reinterpret_cast<F>(0x1404a3000)(raw.data(),p.argument);}
        if(p.mode==2){using F=std::uint64_t(__attribute__((ms_abi)) *)(void*,double);p.changed=std::uint8_t(reinterpret_cast<F>(0x1404a2f40)(raw.data(),p.argument))!=0;}
        if(p.mode==3){std::array<std::uint8_t,96> tick{};std::memcpy(tick.data()+8,&p.tickArgument,8);const void* ptr=tick.data();put(0xd0,ptr);using F=void(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x1405f23a0)(raw.data());std::memcpy(&p.result,raw.data()+0xe8,8);}
        else{using F=std::int64_t(__attribute__((ms_abi)) *)(void*);p.result=reinterpret_cast<F>(0x1404a2ed0)(raw.data());}
        const auto get=[&](unsigned off,auto& v){std::memcpy(&v,raw.data()+off,sizeof(v));};get(8,p.state.sampleRate);get(16,p.state.bpm);get(24,p.state.samplesPerMinute);get(32,p.state.rateScale);get(36,p.state.tempoScale);p.state.tempoDirty=raw[40];get(48,p.state.baseTicks);get(56,p.state.baseFrames);get(64,p.state.offsetFrames);
#else
        if(p.mode==1)setMetronomeClockRate(p.state,p.argument);
        if(p.mode==2)p.changed=setMetronomeClockBpm(p.state,p.argument);
        p.result=p.mode==3?metronomeTickFrame(p.state,p.tickArgument):metronomeClockTicks(p.state);
#endif
        out.write(reinterpret_cast<const char*>(&p),sizeof(p));}
    if(!out)throw std::runtime_error("Clock output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
