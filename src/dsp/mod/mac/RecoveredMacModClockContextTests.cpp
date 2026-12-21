#include "RecoveredMacModClock.hpp"
#include "MacClockContextVectors.hpp"
#include "mod/RecoveredModClock.hpp"
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace mc = reloaded::dsp::mod::mac;
using Clock = mc::MacModClockState;
using Timeline = mc::MacModClockTimeline;
using Context = reloaded::dsp::mod::ModSourceClock;
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool track=false;
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* label){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",label);}}
template<class To,class From>static To bits(From x){static_assert(sizeof(To)==sizeof(From));To y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static T copy(const T& x){T y;std::memcpy(&y,&x,sizeof(y));return y;}
template<class T>static bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
static void assign(Clock& c,const mac_context_golden::Clock& v){
    c.sampleRate=bits<float>(v.fs);c.freeHertz=bits<float>(v.freeHz);c.syncHertz=bits<float>(v.syncHz);
    c.phaseOffset=bits<float>(v.offset);c.synced=v.synced;c.phase=bits<float>(v.phase);c.increment=bits<float>(v.inc);
    c.tempo=bits<double>(v.tempo);c.periodTicks=v.period;
}
static void assign(Timeline& t,const mac_context_golden::Timeline& v){
    t.rateScale=v.rateScale;t.tempoScale=v.tempoScale;t.tempoDirty=v.dirty;
    t.baseTicks=v.ticks;t.baseFrames=v.frames;t.seekOriginTicks=v.origin;t.offsetFrames=v.offsetFrames;
}
static void seed(Clock& c,Timeline& t){
    std::memset(&c,0xa5,sizeof(c));std::memset(&t,0x5a,sizeof(t));
    mc::seedMacModClockColdNumericalState(c,t);
}
static void seedBytes(){
    Clock c,expected;Timeline t,expectedT;
    std::memset(&c,0xa5,sizeof(c));std::memset(&t,0x5a,sizeof(t));
    expected=copy(c);expectedT=copy(t);
    expected.sampleRate=48000;expected.tempo=120;expected.freeHertz=expected.syncHertz=expected.phaseOffset=0;
    expected.synced=0;expected.periodTicks=48000;expected.phase=expected.increment=0;
    expectedT.rateScale=172800000;expectedT.tempoScale=345600000;expectedT.tempoDirty=1;
    expectedT.baseTicks=expectedT.baseFrames=expectedT.seekOriginTicks=0;expectedT.offsetFrames=0;
    mc::seedMacModClockColdNumericalState(c,t);
    check(same(c,expected)&&same(t,expectedT),"cold numeric seed writes only observed fields and preserves padding");
}
static void exactRows(){
    for(const auto& row:mac_context_golden::rows){
        Clock c;Timeline t;std::memset(&c,0xa5,sizeof(c));std::memset(&t,0x5a,sizeof(t));
        assign(c,row.before);assign(t,row.beforeTimeline);
        auto expected=copy(c);auto expectedT=copy(t);assign(expected,row.after);assign(expectedT,row.afterTimeline);
        Context context;std::memset(&context,0x69,sizeof(context));
        context.playing=row.context.playing;context.resync=row.context.resync;
        context.bpm=bits<double>(row.context.bpm);context.seconds=bits<double>(row.context.seconds);context.quarterTicks=row.context.quarter;
        const auto beforeContext=copy(context);
        check(mc::applyMacModClockContext32(c,t,row.context.present?&context:nullptr),"independent full-scalar event accepted");
        check(same(c,expected),"all clock words and padding match exact rational event fixture");
        check(same(t,expectedT),"all timeline words and padding match exact integer event fixture");
        check(same(context,beforeContext),"shared source context remains byte-identical");
    }
}
static void tickGetter(){
    Timeline t;std::memset(&t,0xa5,sizeof(t));t.rateScale=2;t.tempoScale=1;t.baseTicks=0;
    for(std::int32_t value:{-3,-2,-1,0,1,2,3}){
        t.offsetFrames=value;const auto before=copy(t);std::int64_t out=98765;
        const std::int64_t expected=value<0?-((std::int64_t(-value)+1)/2):(std::int64_t(value)+1)/2;
        check(mc::macModClockTimelineTicks(t,out)&&out==expected&&same(t,before),"signed half ties round away and getter preserves timeline");
    }
    t.rateScale=1;t.tempoScale=std::numeric_limits<std::uint32_t>::max();
    t.offsetFrames=std::numeric_limits<std::int32_t>::max();std::int64_t out=0;
    check(mc::macModClockTimelineTicks(t,out)&&out==9223372030412324865LL,"max S32 times max U32 remains exact S64");
    t.offsetFrames=std::numeric_limits<std::int32_t>::min();
    check(mc::macModClockTimelineTicks(t,out)&&out==-9223372034707292160LL,"min S32 times max U32 remains exact S64");
    t.rateScale=std::numeric_limits<std::uint32_t>::max();
    check(mc::macModClockTimelineTicks(t,out)&&out==std::numeric_limits<std::int32_t>::min(),"negative extreme and maximum rounding half do not overflow");
    t.offsetFrames=std::numeric_limits<std::int32_t>::max();
    check(mc::macModClockTimelineTicks(t,out)&&out==std::numeric_limits<std::int32_t>::max(),"positive extreme and maximum rounding half do not overflow");
    t.rateScale=1;t.tempoScale=1;t.baseTicks=std::numeric_limits<std::int64_t>::max();t.offsetFrames=1;out=98765;
    check(!mc::macModClockTimelineTicks(t,out)&&out==98765,"overflowing final tick sum rejects without output write");
    t.baseTicks=std::numeric_limits<std::int64_t>::min();t.offsetFrames=-1;
    check(!mc::macModClockTimelineTicks(t,out)&&out==98765,"underflowing final tick sum rejects without output write");
    t.rateScale=0;
    check(!mc::macModClockTimelineTicks(t,out)&&out==98765,"zero denominator rejects before division or output write");
}
static void guardsAndUnusedFields(){
    Clock c;Timeline t;seed(c,t);Context context;context.resync=0;context.bpm=120;
    auto reject=[&](Clock candidate,Timeline candidateT,const Context* source){
        const auto before=copy(candidate);const auto beforeT=copy(candidateT);
        check(!mc::applyMacModClockContext32(candidate,candidateT,source)&&same(candidate,before)&&same(candidateT,beforeT),
              "invalid used input or late derived result preserves BOTH objects");
    };
    // Null/no-rollover does not inspect any clock fields or scale/tick fields.
    std::memset(&c,0xff,sizeof(c));std::memset(&t,0xff,sizeof(t));t.offsetFrames=0;
    const auto clockPoison=copy(c);auto expectedT=copy(t);expectedT.offsetFrames=32;
    check(mc::applyMacModClockContext32(c,t,nullptr)&&same(c,clockPoison)&&same(t,expectedT),"null no-rollover reads only offset and preserves initialized poison");
    seed(c,t);t.tempoDirty=0;t.rateScale=0;c.synced=2;c.periodTicks=0;
    c.sampleRate=c.freeHertz=c.syncHertz=c.phaseOffset=c.phase=c.increment=bits<float>(0x7fc12345u);
    context.seconds=std::numeric_limits<double>::quiet_NaN();context.quarterTicks=std::numeric_limits<std::int64_t>::min();context.playing=255;
    const auto cleanBefore=copy(c);auto cleanExpected=copy(t);cleanExpected.offsetFrames=32;
    check(mc::applyMacModClockContext32(c,t,&context)&&same(c,cleanBefore)&&same(t,cleanExpected),"clean equal BPM leaves unused floats, flags, period, scales and context fields uninterpreted");
    seed(c,t);c.tempo=std::numeric_limits<double>::quiet_NaN();c.phase=bits<float>(0x7fc12345u);c.freeHertz=1;
    check(mc::applyMacModClockContext32(c,t,&context)&&c.tempo==120&&bits<std::uint32_t>(c.phase)==0x7fc12345u,"dirty BPM replaces unread old NaN tempo and preserves phase payload");
    seed(c,t);t.tempoDirty=0;c.tempo=std::numeric_limits<double>::quiet_NaN();reject(c,t,&context);
    seed(c,t);t.offsetFrames=std::numeric_limits<std::int32_t>::max();reject(c,t,nullptr);
    seed(c,t);t.offsetFrames=0xfffff0;t.baseFrames=std::numeric_limits<std::int64_t>::max()-1;reject(c,t,nullptr);
    t.baseFrames=0;t.baseTicks=std::numeric_limits<std::int64_t>::max();reject(c,t,nullptr);
    t.baseTicks=0;t.rateScale=0;reject(c,t,nullptr);
    seed(c,t);context.bpm=std::numeric_limits<double>::infinity();reject(c,t,&context);
    context.bpm=std::numeric_limits<double>::quiet_NaN();reject(c,t,&context);context.bpm=120;
    seed(c,t);c.sampleRate=0;reject(c,t,&context);
    seed(c,t);c.periodTicks=0;reject(c,t,&context);
    seed(c,t);c.synced=2;reject(c,t,&context);
    seed(c,t);c.freeHertz=std::numeric_limits<float>::infinity();reject(c,t,&context);
    seed(c,t);c.sampleRate=std::numeric_limits<float>::min();c.freeHertz=std::numeric_limits<float>::max();reject(c,t,&context);
    seed(c,t);context.resync=1;context.seconds=.5;context.quarterTicks=0;c.freeHertz=1;t.tempoDirty=0;
    c.phaseOffset=std::numeric_limits<float>::quiet_NaN();reject(c,t,&context);
    seed(c,t);t.tempoDirty=0;c.freeHertz=1;context.seconds=std::numeric_limits<double>::quiet_NaN();reject(c,t,&context);
    seed(c,t);t.tempoDirty=0;c.synced=1;c.phaseOffset=.25f;
    check(mc::applyMacModClockContext32(c,t,&context)&&c.phase==.25f,"synced resync ignores NaN seconds");
    seed(c,t);t.tempoDirty=0;c.freeHertz=1;c.sampleRate=std::numeric_limits<float>::quiet_NaN();context.seconds=.5;
    check(mc::applyMacModClockContext32(c,t,&context)&&c.phase==.5f,"free resync with unchanged BPM does not read sample rate");
    seed(c,t);t.tempoDirty=0;t.baseTicks=std::numeric_limits<std::int64_t>::min();t.offsetFrames=1;t.rateScale=t.tempoScale=1;
    c.freeHertz=1;context.quarterTicks=1;reject(c,t,&context); // Subtraction first overflows despite an alternative total fitting.
    seed(c,t);t.tempoDirty=0;t.baseTicks=std::numeric_limits<std::int64_t>::max();t.offsetFrames=1;c.freeHertz=1;context.quarterTicks=100;
    check(mc::applyMacModClockContext32(c,t,&context)&&c.phase==.5f,"free resync does not spuriously compute overflowing unneeded baseTicks+q");
    seed(c,t);t.tempoDirty=0;t.offsetFrames=std::numeric_limits<std::int32_t>::max();c.freeHertz=1;c.phase=.75f;c.phaseOffset=.125f;
    context.quarterTicks=0;reject(c,t,&context); // Phase/origin already staged; final offset overflow must roll everything back.
}
static void realtime(){
    Clock c;Timeline t;seed(c,t);c.freeHertz=1;c.synced=1;c.phaseOffset=.125f;Context source;
    bool accepted=true;track=true;
    for(unsigned i=0;i<100000;++i){source.playing=std::uint8_t(i%2);source.resync=std::uint8_t(i%97==0);
        source.bpm=i%2?90.125:180.25;source.seconds=double(i)*(32./48000.);source.quarterTicks=std::int64_t(i)*13-12000;
        accepted=mc::applyMacModClockContext32(c,t,&source)&&accepted;
    }
    track=false;
    check(accepted&&allocations==0&&deallocations==0,"100000 warmed context calls count zero ordinary C++ new/delete only");
}
int main(){
    seedBytes();exactRows();tickGetter();guardsAndUnusedFields();realtime();
    std::printf("{\"checks\":%u,\"failures\":%u,\"independent_context_rows\":%zu,\"rt_iterations\":100000,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,std::size(mac_context_golden::rows),allocations,deallocations);
    return failures?1:0;
}
