#include "RecoveredMacModChorusControl.hpp"
#include "MacChorusControlVectors.hpp"
#include "RecoveredMacModClockVectors.hpp"
#include "mod/RecoveredModClock.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace mc=reloaded::dsp::mod::mac;
using Clock=mc::MacModClockState;
using Timeline=mc::MacModClockTimeline;
using Shape=mc::MacModChorusShape;
using Context=reloaded::dsp::mod::ModSourceClock;
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool track=false;
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* why){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",why);}}
template<class To,class From>static To bits(From x){static_assert(sizeof(To)==sizeof(From));To y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static T copy(const T& x){T y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
static void seed(Clock& c,Timeline& t){
    std::memset(&c,0xa5,sizeof(c));std::memset(&t,0x5a,sizeof(t));
    mc::seedMacModClockColdNumericalState(c,t);
}
static Shape triangle(){return {2.f,2.f,.5f,1.f,1.f,0.f};}
static void exactFixtures(){
    for(const auto& row:mac_chorus_golden::rates){
        float result=bits<float>(0x7fc12345u);
        check(mc::macModChorusRateHertz(bits<float>(row.input),result)
              &&bits<std::uint32_t>(result)==row.output,"independent rational rate fixture matches every bit");
    }
    for(const auto& row:mac_chorus_golden::triangles){
        Clock c;std::memset(&c,0xa5,sizeof(c));
        c.phase=bits<float>(row.phase);c.increment=bits<float>(row.increment);
        auto expected=copy(c);expected.phase=bits<float>(row.finalPhase);
        const Shape shape{bits<float>(row.shape[0]),bits<float>(row.shape[1]),bits<float>(row.shape[2]),
            bits<float>(row.shape[3]),bits<float>(row.shape[4]),bits<float>(row.shape[5])};
        const auto shapeBefore=copy(shape);std::array<float,32> out{};
        check(mc::renderMacModChorusTriangle32(out.data(),c,shape),"independent32-value triangle admitted");
        bool exact=true;for(unsigned i=0;i<32;++i)exact=exact&&bits<std::uint32_t>(out[i])==row.output[i];
        check(exact,"independent fused triangle waveform matches all32 words");
        check(same(c,expected)&&same(shape,shapeBefore),"only final phase changes; all other bytes preserved");
    }
}
static void bridgeOrder(){
    Clock c;Timeline t;seed(c,t);const auto shape=triangle();
    c.sampleRate=3.88f;c.freeHertz=4;c.phaseOffset=.125f;c.phase=.875f;c.increment=.25f;
    Context source;source.resync=1;source.seconds=.125;source.bpm=60;
    const auto sourceBefore=copy(source);std::array<float,32> out{};
    check(mc::processMacModChorusControl32(out.data(),c,t,&source,.5f,shape),"resync, BPM change and current rate accepted together");
    bool exact=true;for(auto value:out)exact=exact&&value==.75f;
    check(exact&&c.phase==.625f,"resync uses OLD4Hz then emits CURRENT increment immediately");
    check(c.freeHertz==3.88f&&c.increment==1.f&&c.syncHertz==1.f&&c.tempo==60.,"current rate and direct sync cache commit after resync");
    check(t.offsetFrames==32&&t.tempoDirty==0&&same(source,sourceBefore),"timeline advances once and shared context bytes remain unchanged");

    seed(c,t);c.sampleRate=8;c.synced=1;c.phase=.25f;
    c.phaseOffset=c.freeHertz=c.syncHertz=c.increment=bits<float>(0x7fc12345u);
    t.tempoDirty=0;t.offsetFrames=37;source.resync=0;source.bpm=120;
    source.playing=255;source.seconds=std::numeric_limits<double>::quiet_NaN();
    source.quarterTicks=std::numeric_limits<std::int64_t>::min();
    const auto before=copy(c);auto expected=copy(c);
    expected.freeHertz=.69f;expected.syncHertz=2.f;expected.increment=.25f;
    const auto beforeTimeline=copy(t);auto expectedTimeline=copy(t);expectedTimeline.offsetFrames=69;
    check(mc::processMacModChorusControl32(out.data(),c,t,&source,0.f,shape),"clean equal context ignores unused values and refreshes stale frequency caches");
    constexpr float cycle[]{.5f,1.f,.5f,0.f};exact=true;
    for(unsigned i=0;i<32;++i)exact=exact&&out[i]==cycle[i%4];
    check(exact&&same(c,expected)&&same(t,expectedTimeline),"sync selects directHz and preserves all unrelated clock/timeline bytes");
    check(bits<std::uint32_t>(c.phaseOffset)==bits<std::uint32_t>(before.phaseOffset)
          &&beforeTimeline.baseTicks==t.baseTicks,"unused phase offset payload and origin survive bridge");
}
static void rejectedTransactions(){
    Clock c;Timeline t;seed(c,t);c.freeHertz=4;c.phase=.25f;
    auto shape=triangle();Context source;source.bpm=60;source.resync=1;source.seconds=.125;
    auto reject=[&](Clock& clock,Timeline& timeline,const Shape& form,float rate,const Context* ctx){
        const auto cb=copy(clock);const auto tb=copy(timeline);
        std::array<float,32> out;std::memset(out.data(),0x69,sizeof(out));const auto ob=copy(out);
        check(!mc::processMacModChorusControl32(out.data(),clock,timeline,ctx,rate,form)
              &&same(clock,cb)&&same(timeline,tb)&&same(out,ob),"late bridge rejection preserves both states, padding and all output bytes");
    };
    reject(c,t,shape,std::numeric_limits<float>::quiet_NaN(),&source);
    reject(c,t,shape,-.01f,&source);reject(c,t,shape,1.01f,&source);
    c.sampleRate=0;reject(c,t,shape,.5f,&source);seed(c,t);
    c.periodTicks=0;reject(c,t,shape,.5f,&source);seed(c,t);
    c.synced=2;reject(c,t,shape,.5f,&source);seed(c,t);
    t.offsetFrames=std::numeric_limits<std::int32_t>::max();reject(c,t,shape,.5f,nullptr);seed(c,t);
    shape.split=0;reject(c,t,shape,.5f,&source);shape=triangle();
    shape.leftSlope=std::numeric_limits<float>::infinity();reject(c,t,shape,.5f,&source);shape=triangle();
    c.phase=.25f;shape.upScale=-4;shape.downScale=-4;shape.blend=std::numeric_limits<float>::max();
    reject(c,t,shape,.5f,nullptr);shape=triangle();
    const auto cb=copy(c);const auto tb=copy(t);
    check(!mc::processMacModChorusControl32(nullptr,c,t,nullptr,.5f,shape)&&same(c,cb)&&same(t,tb),"null output rejects without state writes");

    std::array<float,32> out;std::memset(out.data(),0x69,sizeof(out));const auto ob=copy(out);
    auto rejectTriangle=[&]{const auto before=copy(c);check(!mc::renderMacModChorusTriangle32(out.data(),c,shape)&&same(c,before)&&same(out,ob),"triangle guard preserves phase and all output words");};
    c.phase=bits<float>(0x7fc12345u);rejectTriangle();
    c.phase=-.01f;rejectTriangle();c.phase=1.01f;rejectTriangle();
    c.phase=.25f;c.increment=-.01f;rejectTriangle();
    c.increment=std::numeric_limits<float>::infinity();rejectTriangle();
    float rateOut=bits<float>(0x7fc12345u);
    for(float invalid:{-.01f,1.01f,std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()})
        check(!mc::macModChorusRateHertz(invalid,rateOut)&&bits<std::uint32_t>(rateOut)==0x7fc12345u,"rate guard preserves output NaN payload");

    seed(c,t);c.phase=bits<float>(0x7fc12345u);c.phaseOffset=bits<float>(0x7fc12345u);
    auto expected=copy(c);expected.freeHertz=3.88f;expected.syncHertz=2.f;expected.increment=3.88f/48000.f;
    check(mc::refreshMacModClockChorusHertz(c,3.88f)&&same(c,expected),"frequency refresh never reads or canonicalizes phase payload");
    const auto frequencyBefore=copy(c);
    check(!mc::refreshMacModClockChorusHertz(c,std::numeric_limits<float>::infinity())&&same(c,frequencyBefore),"invalid frequency preserves all state bytes");
}
static void directFrequencyDiscriminators(){
    for(unsigned i=21;i<25;++i){
        const auto& row=mac_clock_golden::rates[i];Clock c;Timeline t;seed(c,t);
        c.sampleRate=44100;c.tempo=bits<double>(row.tempo);c.periodTicks=row.period;
        c.synced=1;c.phase=.25f;c.phaseOffset=bits<float>(0x7fc12345u);
        auto expected=copy(c);expected.freeHertz=3.88f;
        expected.syncHertz=bits<float>(row.syncHz);expected.increment=bits<float>(row.syncInc);
        check(row.syncHz!=row.noteHz&&row.syncInc!=row.noteInc,
              "independent fixture discriminates direct division from reciprocal times tempo");
        check(mc::refreshMacModClockChorusHertz(c,3.88f)&&same(c,expected),
              "new per-block refresh matches direct-division discriminator and preserves phase bits");
        t.tempoDirty=0;Context context;context.bpm=c.tempo;
        std::array<float,32> out{};const auto shape=triangle();
        check(mc::processMacModChorusControl32(out.data(),c,t,&context,.5f,shape)
              &&bits<std::uint32_t>(c.syncHertz)==row.syncHz
              &&bits<std::uint32_t>(c.increment)==row.syncInc&&t.offsetFrames==32,
              "equal-BPM bridge still performs the C direct refresh");
    }
}
static void steadyStateAllocations(){
    Clock c;Timeline t;seed(c,t);const auto shape=triangle();std::array<float,32> out{};
    check(mc::processMacModChorusControl32(out.data(),c,t,nullptr,.5f,shape),"real-time path warmed successfully");
    bool ok=true;track=true;
    for(unsigned i=0;i<100000;++i)ok=mc::processMacModChorusControl32(out.data(),c,t,nullptr,.5f,shape)&&ok;
    track=false;
    check(ok&&allocations==0&&deallocations==0,"100000 warmed bridge blocks have no ordinary C++ new/delete");
    check(t.offsetFrames==3200032,"one timeline advance for every warmed/rendered block");
}
int main(){
    exactFixtures();bridgeOrder();rejectedTransactions();directFrequencyDiscriminators();steadyStateAllocations();
    std::printf("%u checks, %u failures;100000 warmed blocks;ordinary C++ allocations=%u frees=%u\n",checks,failures,allocations,deallocations);
    return failures?1:0;
}
