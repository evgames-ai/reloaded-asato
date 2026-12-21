#include "RecoveredMetronome.hpp"
#include "../ReviewedPeImage.hpp"
#include <cmath>
#include <iostream>
#ifdef METRONOME_REFERENCE_X86
#include "MetronomeRegions.inc"
#include <signal.h>
#include <sys/ucontext.h>
#endif
using namespace reloaded::dsp::metronome;
struct Packet {MetronomeState state;MetronomeSourceClock clock;std::array<std::array<float,32>,2> audio;std::uint32_t count,events,seed,kind;};
#ifdef METRONOME_REFERENCE_X86
class Original {
    alignas(64)std::array<std::uint8_t,0xca8> core{};
    static constexpr std::size_t player=0x4c0;
    template<class T>T& at(std::size_t off){return *reinterpret_cast<T*>(core.data()+off);}
    template<class T>T& p(std::size_t off){return at<T>(player+off);}
    void event(unsigned off,std::uint64_t vtable){p<std::uint64_t>(off)=0x145cd8ff0;p<void*>(off+0x48)=core.data()+player+off+0x10;p<std::uint64_t>(off+0x10)=vtable;p<void*>(off+0x18)=core.data()+player;}
    void* frameEvent(int id){return id<0?nullptr:core.data()+player+(id==0?0x68:0xe0);}
    int eventIndex(void* pointer){if(!pointer)return-1;if(pointer==frameEvent(0))return 0;if(pointer==frameEvent(1))return 1;throw std::runtime_error("Unexpected original event pointer");}
public:
    Original(const MetronomeState& s){p<std::uint64_t>(0)=0x145cdcb20;p<std::uint64_t>(0xc8)=0x145cdc928;p<void*>(0xd8)=core.data()+player+0xc8;
        event(0x68,0x145cd9228);event(0xe0,0x145cd91b8);event(0x248,0x145cdc940);
        const auto& c=s.clock;p<double>(8)=c.sampleRate;p<double>(16)=c.bpm;p<double>(24)=c.samplesPerMinute;p<std::uint32_t>(32)=c.rateScale;p<std::uint32_t>(36)=c.tempoScale;p<std::uint8_t>(40)=std::uint8_t(c.tempoDirty);
        p<std::int64_t>(48)=c.baseTicks;p<std::int64_t>(56)=c.baseFrames;p<std::int32_t>(64)=c.offsetFrames;p<std::int64_t>(72)=s.seekOrigin;p<std::uint8_t>(80)=std::uint8_t(s.playing);
        p<std::int32_t>(0x230)=s.currentTick;p<std::int32_t>(0x234)=s.lastTick;p<std::uint8_t>(0x238)=!s.controls.active;p<std::uint8_t>(0x239)=std::uint8_t(s.playingDirty);
        p<std::int32_t>(0x23c)=s.numerator;p<std::int32_t>(0x240)=s.denominator;p<std::uint8_t>(0x244)=std::uint8_t(s.rhythmDirty);p<std::uint32_t>(0x788)=s.patternLength;p<float>(0x78c)=s.swing;
        at<std::uint8_t>(0xc60)=std::uint8_t(s.seekDirty);at<unsigned>(0xc9c)=s.beats;at<unsigned>(0xca0)=s.controls.noteLength;
        constexpr std::uint64_t samples[6][3]{{0x145a19920,0x1459defa0,0x145a254a0},{0x145a225c0,0x1459acaf0,0x145a1f6e0},{0x1459fc460,0x1459ff340,0x145a46010},{0x1459a9c10,0x145a2b260,0x1459a6d30},{0x1459e4d60,0x145a02220,0x1459af9d0},{0x145a2e140,0x1459c70d0,0x145990d50}};
        for(unsigned v=0;v<3;++v){auto voice=s.voices[v];voice.int16Samples=reinterpret_cast<const std::int16_t*>(samples[s.controls.soundSet][v]);at<MetronomeVoiceState>(0x600+v*0x50)=voice;
            for(unsigned i=0;i<52;++i){p<std::uint8_t>(0x2a8+v*0x1a0+i*8)=std::uint8_t(s.patterns[v][i].muted);p<float>(0x2ac+v*0x1a0+i*8)=s.patterns[v][i].offset;}}
        for(unsigned i=0;i<13;++i)at<unsigned>(0xc68+i*4)=s.controls.steps[i];
        p<void*>(0x58)=frameEvent(s.eventHead);for(unsigned e=0;e<2;++e){const unsigned off=e==0?0x68:0xe0;p<std::int64_t>(off+8)=s.eventFrames[e];p<void*>(off+0x58)=frameEvent(s.eventNext[e]);
            bool queued=false;for(int id=s.eventHead;id>=0;id=s.eventNext[unsigned(id)])if(id==int(e))queued=true;p<void*>(off+0x50)=queued?core.data()+player+0x58:nullptr;}
        p<void*>(0xd0)=s.tickQueued?core.data()+player+0x248:nullptr;p<void*>(0x298)=s.tickQueued?core.data()+player+0xd0:nullptr;p<std::int64_t>(0x250)=s.tickDue;
    }
    void controls(const MetronomeControls& before,const MetronomeControls& next){using F=void(__attribute__((ms_abi)) *)(void*,float);const auto call=[&](std::uint64_t address,float value){reinterpret_cast<F>(address)(core.data(),value);};
        if(before.timeSignature!=next.timeSignature)call(0x140603720,float(next.timeSignature));
        if(before.noteLength!=next.noteLength)call(0x140603760,float(next.noteLength));
        if(before.soundSet!=next.soundSet)call(0x1406042f0,float(next.soundSet));
        if(before.volumeDecibels!=next.volumeDecibels)call(0x1406037a0,next.volumeDecibels);
        if(before.pan!=next.pan)call(0x1406037e0,next.pan);
        if(before.active!=next.active)call(0x140603800,float(next.active));
        for(unsigned i=0;i<13;++i)if(before.steps[i]!=next.steps[i])call(0x140603830+48*i,float(next.steps[i]));
    }
    void process(std::array<std::array<float,32>,2>& audio,MetronomeSourceClock& source){at<void*>(0xc58)=&source;using F=void(__attribute__((ms_abi)) *)(void*,float**);float* channels[]{audio[0].data(),audio[1].data()};
        reinterpret_cast<F>(0x140604140)(core.data(),channels);}
    void get(MetronomeState& s){auto& c=s.clock;c.sampleRate=p<double>(8);c.bpm=p<double>(16);c.samplesPerMinute=p<double>(24);c.rateScale=p<unsigned>(32);c.tempoScale=p<unsigned>(36);c.tempoDirty=p<std::uint8_t>(40);c.baseTicks=p<std::int64_t>(48);c.baseFrames=p<std::int64_t>(56);c.offsetFrames=p<std::int32_t>(64);
        s.seekOrigin=p<std::int64_t>(72);s.playing=p<std::uint8_t>(80);s.currentTick=p<std::int32_t>(0x230);s.lastTick=p<std::int32_t>(0x234);s.playingDirty=p<std::uint8_t>(0x239);s.numerator=p<std::int32_t>(0x23c);s.denominator=p<std::int32_t>(0x240);s.rhythmDirty=p<std::uint8_t>(0x244);s.seekDirty=at<std::uint8_t>(0xc60);s.patternLength=p<unsigned>(0x788);s.beats=at<unsigned>(0xc9c);s.swing=p<float>(0x78c);
        for(unsigned v=0;v<3;++v){s.voices[v]=at<MetronomeVoiceState>(0x600+v*0x50);s.voices[v].int16Samples=nullptr;for(unsigned i=0;i<52;++i){s.patterns[v][i].muted=p<std::uint8_t>(0x2a8+v*0x1a0+i*8);s.patterns[v][i].offset=p<float>(0x2ac+v*0x1a0+i*8);}}
        s.eventHead=eventIndex(p<void*>(0x58));for(unsigned e=0;e<2;++e){const unsigned off=e==0?0x68:0xe0;s.eventNext[e]=eventIndex(p<void*>(off+0x58));s.eventFrames[e]=p<std::int64_t>(off+8);}
        s.tickQueued=p<void*>(0xd0)!=nullptr;s.tickDue=p<std::int64_t>(0x250);
    }
};
#endif
static void rebind(MetronomeState& s){for(unsigned v=0;v<3;++v)s.voices[v].int16Samples=metronomeSample(s.controls.soundSet,v).samples;}
int main(int argc,char** argv){try{
#ifdef METRONOME_REFERENCE_X86
    struct sigaction action{};action.sa_flags=SA_SIGINFO;action.sa_sigaction=[](int sig,siginfo_t* info,void* context){auto* u=static_cast<ucontext_t*>(context);std::fprintf(stderr,"signal%d address%p rip%llx rcx%llx rdx%llx rax%llx rbx%llx rdi%llx\n",sig,info->si_addr,u->uc_mcontext->__ss.__rip,u->uc_mcontext->__ss.__rcx,u->uc_mcontext->__ss.__rdx,u->uc_mcontext->__ss.__rax,u->uc_mcontext->__ss.__rbx,u->uc_mcontext->__ss.__rdi);auto* stack=reinterpret_cast<const std::uint64_t*>(u->uc_mcontext->__ss.__rsp);for(unsigned i=0;i<24;++i)std::fprintf(stderr,"%u:%llx ",i,stack[i]);for(unsigned i=0;i<8;++i)std::fprintf(stderr,"VT%u:%llx ",i,reinterpret_cast<const std::uint64_t*>(0x145cdcb20)[i]);std::fputc('\n',stderr);std::_Exit(128+sig);};sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
#endif
    if((argc==3||argc==4)&&std::string(argv[1])=="--generate"){
        const unsigned seed=argc==4?unsigned(std::stoul(argv[3])):604140u;
        std::ofstream out(argv[2],std::ios::binary);unsigned snapshots=0;
        for(unsigned i=0;i<96;++i){Packet p{};MetronomeControls c;c.active=i%7!=0;c.timeSignature=i%21;c.noteLength=i%4;c.soundSet=i%6;c.pan=float(int(i%11)-5)*.2f;c.volumeDecibels=float(int(i%25)-12);
            for(unsigned j=0;j<13;++j)c.steps[j]=std::uint8_t((i+j)%4);prepareMetronome48k(p.state,c);p.clock.playing=1;p.clock.bpm=40.+double((i*1664525u+seed*1013904223u)%20000001u)/100000.;p.clock.quarterTicks=std::int64_t(i%9)*12345-49380;p.clock.resync=1;
            p.count=i<64?1u:4097u;p.events=i%2;p.seed=i+1+seed;p.kind=i%3;for(auto& v:p.state.voices)v.int16Samples=nullptr;
            if(i>=88){p.state.clock.offsetFrames=0xffffe0;p.state.clock.baseFrames=123;p.state.clock.baseTicks=777;}
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));snapshots+=p.count;
        }std::cout<<"{\"cases\":96,\"snapshots\":"<<snapshots<<",\"packet_bytes\":"<<sizeof(Packet)<<",\"seed\":"<<seed<<"}\n";return 0;
    }
    if(argc!=4)throw std::runtime_error("Expected PE corpus output");const auto corpus=reloaded::oracle::readFile(argv[2]);if(corpus.empty()||corpus.size()%sizeof(Packet))throw std::runtime_error("Invalid metronome corpus");
#ifdef METRONOME_REFERENCE_X86
    reloaded::oracle::ReviewedPeImage image(argv[1],metronomeRegions,std::size(metronomeRegions));
#endif
    std::ofstream out(argv[3],std::ios::binary);unsigned caseNumber=0;
    for(std::size_t at=0;at<corpus.size();at+=sizeof(Packet),++caseNumber){Packet p;std::memcpy(&p,corpus.data()+at,sizeof(p));if(!p.count||p.count>8192)throw std::runtime_error("Metronome packet bounds");const auto caseSeed=p.seed;
#ifdef METRONOME_REFERENCE_X86
        Original original(p.state);
#else
        rebind(p.state);
#endif
        for(unsigned block=0;block<p.count;++block){p.clock.resync=std::uint8_t(block==0||(p.events&&block%109==0));
            if(p.events&&block%17==0){const auto old=p.state.controls;auto next=old;next.active=block%51!=0;next.pan=float(int(block%11)-5)*.2f;next.volumeDecibels=float(int(block%25)-12);if(block%51==0){next.timeSignature=(block/51+caseNumber)%21;next.noteLength=(block/51)%4;next.soundSet=(block/51)%6;}next.steps[block%13]=std::uint8_t(block%4);
#ifdef METRONOME_REFERENCE_X86
                original.controls(old,next);p.state.controls=next;
#else
                if(!setMetronomeControls(p.state,next))throw std::runtime_error("Native controls refused");
#endif
            }
            if(p.events&&block%43==0){p.clock.bpm=40.+double((block/43+caseNumber*7919u+caseSeed*1664525u)%20000001u)/100000.;p.clock.playing=std::uint8_t(block%129!=0);}
            if(p.clock.resync)p.clock.quarterTicks=std::int64_t(block%997)*12345-49380;
            for(unsigned j=0;j<32;++j){p.audio[0][j]=p.kind==0?0.f:float(int((p.seed*1664525u+1013904223u)>>16)-32768)*.000003814697265625f;p.seed=p.seed*1664525u+1013904223u;p.audio[1][j]=p.kind==2? -p.audio[0][j]:p.audio[0][j]*.5f;}
#ifdef METRONOME_REFERENCE_X86
            original.process(p.audio,p.clock);original.get(p.state);
#else
            if(!processMetronomeBlock32(p.audio[0].data(),p.audio[1].data(),p.state,p.clock))throw std::runtime_error("Native clock refused");for(auto& v:p.state.voices)v.int16Samples=nullptr;
#endif
            out.write(reinterpret_cast<const char*>(&p),sizeof(p));
#ifndef METRONOME_REFERENCE_X86
            rebind(p.state);
#endif
        }
    }if(!out)throw std::runtime_error("Metronome output write failed");return 0;
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
