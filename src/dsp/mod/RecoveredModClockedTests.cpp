#include "RecoveredModMono.hpp"
#include "RecoveredModClock.hpp"
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
using namespace reloaded::dsp::mod;
static_assert(sizeof(ModChorusState)==16960&&sizeof(ModMonoState)==19180&&sizeof(ModTriangleState)==40);
static_assert(offsetof(ModChorusState,oscillator)==28&&offsetof(ModChorusState,ring)==260);
static_assert(offsetof(ModMonoState,chorus)==208&&offsetof(ModMonoState,publicParameters)==18340);
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool trackAllocations=false;
void* operator new(std::size_t n){if(trackAllocations)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(trackAllocations&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* label){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",label);}}
template<class T>static bool equal(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
template<class T>static void copy(T& a,const T& b){std::memcpy(&a,&b,sizeof(T));}
static std::uint32_t bits(float x){std::uint32_t v;std::memcpy(&v,&x,4);return v;}
static void prepareClock(ModClockState& c,const ModChorusState& s){
    prepareModClock(c,s.sampleRate,s.frequency);c.phase=s.oscillator.phase;c.increment=s.oscillator.increment;
    c.timer.offsetFrames=std::int32_t(s.clockSamples);
}
static std::array<float,32> signal(unsigned& seed){
    std::array<float,32> result;for(auto& x:result){seed=seed*1664525u+1013904223u;x=float(int(seed>>16)-32768)*.00000095367431640625f;}return result;
}
static bool legacyParity(){
    for(unsigned selected=0;selected<3;++selected){
        ModMonoState old,clocked;ModMonoControls controls;controls.mode=float(selected);controls.rate=.17f;controls.intensity=.61f;
        prepareModMono(48000,controls,old);copy(clocked,old);ModClockState c;prepareClock(c,clocked.chorus);unsigned seed=selected+1;
        for(unsigned block=0;block<2048;++block){
            if(block%97==0){controls.rate=float(block%101)*.01f;controls.intensity=float((block*3)%101)*.01f;
                controls.mode=float((block/97+selected)%3);controls.bypass=float(block%194==0);controls.outputDb=float(int(block%13)-6);
                setModMonoControls(controls,old);setModMonoControls(controls,clocked);}
            auto a=signal(seed),b=a;processModMonoBlock32(a.data(),old);processModMonoClockedBlock32(b.data(),clocked,c,nullptr);
            if(!equal(a,b)||!equal(old,clocked)||c.timer.offsetFrames!=std::int32_t(clocked.chorus.clockSamples))return false;
        }
    }return true;
}
static void directWrapperParity(){
    for(unsigned kind=0;kind<2;++kind){ModMonoState a,b;ModMonoControls controls;controls.mode=2;prepareModMono(48000,controls,a);copy(b,a);
        ModClockState c;prepareClock(c,b.chorus);unsigned seed=17;bool ok=true;
        for(unsigned i=0;i<512;++i){auto x=signal(seed),y=x;
            if(kind==0){processModModelBlock32(x.data(),a);processModModelClockedBlock32(y.data(),b,c,nullptr);}
            else{processModMonoAudioBlock32(x.data(),a);processModMonoAudioClockedBlock32(y.data(),b,c,nullptr);}
            ok=ok&&equal(x,y)&&equal(a,b);}
        check(ok,kind==0?"model wrapper null parity":"audio wrapper null parity");}
}
int main(){
    check(legacyParity(),"6144 blocks: legacy layout/audio/state with automation and null context");directWrapperParity();
    {
        ModChorusState s;prepareModChorus(48000,0,.61f,0,1,s);ModClockState c;prepareClock(c,s);s.oscillator.phase=.75f;
        s.nativeRate=1;ModSourceClock frame;frame.resync=1;frame.seconds=.375;frame.bpm=90;frame.quarterTicks=-12000;auto before=frame;
        std::array<float,32> audio{};processModChorusClockedBlock32(audio.data(),s,c,&frame);
        // Independent binary32 arithmetic: float(.69f*.375), then32 additions
        // of float(7.19f/48000.f); this distinguishes old-Hz resync ordering.
        check(bits(s.oscillator.phase)==0x3e86ef21,"resync uses previous Hz before new rate");
        check(c.phase==s.oscillator.phase&&c.increment==s.oscillator.increment,"phase/increment writeback");
        check(c.freeHertz==s.frequency&&s.frequency==7.19f,"frequency writeback");
        check(c.timer.offsetFrames==32&&s.clockSamples==32,"sample count mirror");
        check(c.synced==0&&c.periodTicks==48000,"public sync/note defaults preserved");
        check(equal(frame,before),"source frame immutable");
        c.timer.offsetFrames=64;s.clockSamples=64;frame.resync=0;frame.bpm=120;
        processModChorusClockedBlock32(audio.data(),s,c,&frame);
        check(c.timer.offsetFrames==32&&s.clockSamples==32,"BPM ratio reset mirrors clock offset");
    }
    {
        ModChorusState a,b;prepareModChorus(48000,.1f,.61f,0,0,a);copy(b,a);a.oscillator.phase=.25f;b.oscillator.phase=.75f;
        ModClockState ca,cb;prepareClock(ca,a);copy(cb,ca);ModSourceClock frame;frame.resync=1;frame.seconds=.375;
        auto x=std::array<float,32>{},y=x;processModChorusClockedBlock32(x.data(),a,ca,&frame);
        frame.playing=1;processModChorusClockedBlock32(y.data(),b,cb,&frame);
        check(equal(x,y)&&equal(a,b)&&equal(ca,cb),"resync shared across channels and playing ignored");
        check(frame.resync==1,"consumer does not clear shared resync");
    }
    {
        ModMonoState s;ModMonoControls controls;prepareModMono(48000,controls,s);ModClockState c;prepareClock(c,s.chorus);auto old=c;
        ModSourceClock frame;frame.resync=1;frame.seconds=.375;std::array<float,32> audio{};
        processModMonoClockedBlock32(audio.data(),s,c,&frame);check(equal(c,old),"Tremolo does not advance Chorus clock");
        controls.mode=2;controls.bypass=1;prepareModMono(48000,controls,s);prepareClock(c,s.chorus);
        processModMonoClockedBlock32(audio.data(),s,c,&frame);check(c.timer.offsetFrames==32,"outer bypass retains selected-model processing");
        controls.bypass=0;controls.rate=0;prepareModMono(48000,controls,s);prepareClock(c,s.chorus);
        setModMonoParameter(ModMonoParameter::rate,1,s);processModMonoAudioClockedBlock32(audio.data(),s,c,&frame);
        check(s.chorus.nativeRate==0,"audio-only wrapper does not dispatch parameters");
        processModMonoClockedBlock32(audio.data(),s,c,&frame);check(s.chorus.nativeRate==1,"public wrapper dispatches once before model");
    }
    {
        std::array<ModMonoState,2> s;std::array<ModClockState,2> c;ModMonoControls controls;controls.mode=2;
        for(unsigned channel=0;channel<2;++channel){prepareModMono(48000,controls,s[channel]);prepareClock(c[channel],s[channel].chorus);}
        ModSourceClock frame;unsigned seed=101;bool finite=true;trackAllocations=true;
        for(unsigned block=0;block<4096;++block){frame.resync=std::uint8_t(block%127==0);frame.bpm=block<2048?120.:90.;auto a=signal(seed),b=a;
            processModMonoClockedBlock32(a.data(),s[0],c[0],&frame);processModMonoClockedBlock32(b.data(),s[1],c[1],&frame);
            finite=finite&&equal(a,b);for(auto x:a)finite=finite&&std::isfinite(x);
            frame.seconds+=32./48000.;frame.quarterTicks+=64;}
        trackAllocations=false;check(finite,"clocked dual audio finite/equal");check(allocations==0&&deallocations==0,"RT zero allocations/deallocations");
    }
    std::printf("{\"checks\":%u,\"failures\":%u,\"legacy_parity_blocks\":7168,\"clocked_rt_channel_blocks\":8192,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,allocations,deallocations);return failures?1:0;
}
