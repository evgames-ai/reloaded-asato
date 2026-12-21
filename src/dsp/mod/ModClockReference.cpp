#include "RecoveredModClock.hpp"
#include "../ReviewedPeImage.hpp"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#ifdef MOD_CLOCK_REFERENCE_X86
#include "ModClockReferenceRegions.inc"
#endif
using namespace reloaded::dsp::mod;
struct Packet {
    ModClockState state;
    ModSourceClock source;
    double argument=0.;
    float floatArgument=0.f;
    std::uint32_t operation=0,hasContext=0,note=0,count=1,seed=0;
};
static std::uint64_t snapshots=0;
static void writeState(std::ostream& out,const ModClockState& s,std::uint32_t result,std::uint32_t changed){
    // Canonical semantic fields only: no C++ padding or process pointers.
    const auto write=[&](const auto& value){out.write(reinterpret_cast<const char*>(&value),sizeof(value));};
    const auto& c=s.timer;write(c.sampleRate);write(c.bpm);write(c.samplesPerMinute);
    write(c.rateScale);write(c.tempoScale);write(c.tempoDirty);write(c.baseTicks);write(c.baseFrames);write(c.offsetFrames);
    write(s.seekOriginTicks);write(s.sampleRate);write(s.freeHertz);write(s.syncHertz);write(s.phaseOffset);
    write(s.synced);write(s.periodTicks);write(s.phase);write(s.increment);write(s.resetPhase);write(result);write(changed);++snapshots;
}
#ifdef MOD_CLOCK_REFERENCE_X86
class Original {
    alignas(64)std::array<std::uint8_t,0x540> object{};
    // Owned tables contain only the actual reviewed slots used by this profile.
    std::array<std::uint64_t,8> timerVtable{{0,0x1405f1e50,0,0x1405f2370,0x1405f1f10,0x1403d4540,0x1403d4540,0x1403d4540}};
    std::array<std::uint64_t,6> callableVtable{{0,0,0x1405f3270,0,0,0}};
    static constexpr unsigned clock=0x3c0,timer=clock+0x10;
    template<class T>void put(unsigned off,const T& value){std::memcpy(object.data()+off,&value,sizeof(value));}
    template<class T>T get(unsigned off)const{T v;std::memcpy(&v,object.data()+off,sizeof(v));return v;}
public:
    explicit Original(const ModClockState& s){
        const auto& c=s.timer;put(timer,timerVtable.data());put(timer+8,c.sampleRate);put(timer+16,c.bpm);put(timer+24,c.samplesPerMinute);
        put(timer+32,c.rateScale);put(timer+36,c.tempoScale);put(timer+40,std::uint8_t(c.tempoDirty));
        put(timer+48,c.baseTicks);put(timer+56,c.baseFrames);put(timer+64,c.offsetFrames);put(timer+72,s.seekOriginTicks);
        // Primary seek notification; its source callback dispatches a no-op.
        put(timer+0x78,callableVtable.data());put(timer+0x80,object.data()+timer);put(timer+0xb0,object.data()+timer+0x78);
        put(clock,s.sampleRate);put(clock+0x150,s.freeHertz);put(clock+0x154,s.syncHertz);put(clock+0x158,s.phaseOffset);
        put(clock+0x15c,std::uint8_t(s.synced));put(clock+0x160,s.periodTicks);put(clock+0x168,s.phase);put(clock+0x16c,s.increment);put(clock+0x170,s.resetPhase);
        put(0x3a8,s.freeHertz); //608f10's outer frequency, coherent with inner state.
    }
    std::uint32_t run(unsigned op,Packet& p,std::uint32_t& changed){
        put(clock+8,p.hasContext?&p.source:nullptr);changed=0;
        using F=void(__attribute__((ms_abi)) *)(void*);
        using FF=void(__attribute__((ms_abi)) *)(void*,float);
        if(op==0)reinterpret_cast<F>(0x140606350)(object.data()+clock);
        if(op==1)reinterpret_cast<F>(0x140606260)(object.data()+clock);
        if(op==2){using U=std::uint64_t(__attribute__((ms_abi)) *)(void*);const auto value=reinterpret_cast<U>(0x1406063c0)(object.data()+clock);
            if(get<void*>(timer+0x58)||get<void*>(timer+0xb8)||get<void*>(timer+0xc0))throw std::runtime_error("Unexpected surviving timer event");return std::uint32_t(value);}
        if(op==3){const auto before=get<std::uint8_t>(clock+0x15c);reinterpret_cast<FF>(0x140606510)(object.data(),p.floatArgument);changed=before!=get<std::uint8_t>(clock+0x15c);}
        if(op==4){reinterpret_cast<FF>(0x140606550)(object.data(),float(p.note));changed=1;}
        if(op==5)reinterpret_cast<FF>(0x140608f10)(object.data()+0x380,float(p.argument));
        return 0;
    }
    void frequency(float value){put(clock+0x150,value);put(0x3a8,value);using F=void(__attribute__((ms_abi)) *)(void*);reinterpret_cast<F>(0x140606350)(object.data()+clock);}
    void read(ModClockState& s)const{
        auto& c=s.timer;c.sampleRate=get<double>(timer+8);c.bpm=get<double>(timer+16);c.samplesPerMinute=get<double>(timer+24);
        c.rateScale=get<std::uint32_t>(timer+32);c.tempoScale=get<std::uint32_t>(timer+36);c.tempoDirty=get<std::uint8_t>(timer+40);
        c.baseTicks=get<std::int64_t>(timer+48);c.baseFrames=get<std::int64_t>(timer+56);c.offsetFrames=get<std::int32_t>(timer+64);s.seekOriginTicks=get<std::int64_t>(timer+72);
        s.sampleRate=get<float>(clock);s.freeHertz=get<float>(clock+0x150);s.syncHertz=get<float>(clock+0x154);s.phaseOffset=get<float>(clock+0x158);
        s.synced=get<std::uint8_t>(clock+0x15c);s.periodTicks=get<std::int64_t>(clock+0x160);s.phase=get<float>(clock+0x168);s.increment=get<float>(clock+0x16c);s.resetPhase=get<float>(clock+0x170);
    }
};
#endif
static std::uint32_t nativeOperation(unsigned op,Packet& p,std::uint32_t& changed){
    auto& s=p.state;const auto* frame=p.hasContext?&p.source:nullptr;changed=0;
    if(op==0)refreshModClockFrequency(s);
    if(op==1)resyncModClockPhase(s,frame);
    if(op==2)return applyModClockContext32(s,frame);
    if(op==3)changed=setModClockSynced(s,p.floatArgument,frame);
    if(op==4)changed=setModClockNoteIndex(s,p.note);
    if(op==5)setModClockSampleRate(s,float(p.argument));return 0;
}
int main(int argc,char** argv){try{
    if(argc>=3&&std::string(argv[1])=="--generate"){
        const auto seed=argc==4?unsigned(std::stoul(argv[3])):606350u;std::mt19937 random(seed);std::ofstream out(argv[2],std::ios::binary);
        const float rates[]{8000,16000,22050,32000,44100,48000,88200,96000,176400,192000};
        for(unsigned i=0;i<20000;++i){Packet p{};prepareModClock(p.state,rates[i%10],float(random()%720001)*.00001f);
            p.operation=i%7;p.hasContext=i%5!=0;p.count=p.operation==6?17:1;p.note=i%21;p.seed=seed+i;
            auto& s=p.state;s.timer.bpm=40.+double(random()%20000001)/100000.;s.timer.tempoScale=std::uint32_t(std::round(s.timer.bpm*2880000.));s.timer.tempoDirty=i%11==0;
            s.timer.baseTicks=std::int64_t(random()%2000001)-1000000;s.timer.baseFrames=std::int64_t(random()%2000001)-1000000;
            s.timer.offsetFrames=i%13==0?0xfffff0:int(random()%1000001);s.seekOriginTicks=std::int64_t(random()%1000001)-500000;
            s.phaseOffset=float(int(random()%400001)-200000)*.00001f;s.phase=float(random()%1000001)*.000001f;s.synced=i%2;
            setModClockNoteIndex(s,i%21);p.source.playing=std::uint8_t(i%2);p.source.resync=std::uint8_t(i%3!=0);
            p.source.bpm=i%4==0?90.:i%4==1?120.:double(random()%110000001)*.00001;p.source.seconds=double(int(random()%20000001)-10000000)*.0001;
            p.source.quarterTicks=std::int64_t(random()%10000001)-5000000;p.floatArgument=i%3==0?.5f:i%3==1?0.f:1.f;p.argument=rates[random()%10];
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));}
        std::cout<<"{\"cases\":20000,\"packet_bytes\":"<<sizeof(Packet)<<",\"snapshot_bytes\":112,\"seed\":"<<seed<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");
    const auto corpus=reloaded::oracle::readFile(argv[2]);if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Malformed corpus");
#ifdef MOD_CLOCK_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],modClockRegions,std::size(modClockRegions));
#endif
    std::ofstream out(argv[3],std::ios::binary);
    for(std::size_t at=0;at<corpus.size();at+=sizeof(Packet)){Packet p;std::memcpy(&p,corpus.data()+at,sizeof(p));
        if(p.operation>6||!p.count||p.count>32||p.note>20)throw std::runtime_error("Corpus bounds refused");
#ifdef MOD_CLOCK_REFERENCE_X86
        Original original(p.state);
#endif
        for(unsigned i=0;i<p.count;++i){const auto op=p.operation==6?2:p.operation;
            if(p.operation==6){p.source.resync=std::uint8_t(i%5==0);p.source.bpm=i<8?120.:90.;}
            std::uint32_t changed=0,result=0;
#ifdef MOD_CLOCK_REFERENCE_X86
            result=original.run(op,p,changed);if(p.operation==6)original.frequency(.69f+float(i)*.2f);original.read(p.state);
#else
            result=nativeOperation(op,p,changed);if(p.operation==6)setModClockFreeHertz(p.state,.69f+float(i)*.2f);
#endif
            writeState(out,p.state,result,changed);p.source.seconds+=32./48000.;p.source.quarterTicks+=51;
        }
    }
    if(!out)throw std::runtime_error("Output write failed");std::cout<<"{\"snapshots\":"<<snapshots<<",\"snapshot_bytes\":112}\n";return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
