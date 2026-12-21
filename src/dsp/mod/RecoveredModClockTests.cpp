#include "RecoveredModClock.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>
using namespace reloaded::dsp::mod;
static bool countAllocations=false;static unsigned allocations=0,deallocations=0,checks=0,failures=0;
void* operator new(std::size_t n){if(countAllocations)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countAllocations&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool value,const char* name){++checks;if(!value){++failures;std::fprintf(stderr,"FAIL %s\n",name);}}
int main(){
    ModClockState s;prepareModClock(s,48000,1);check(s.periodTicks==48000,"ctor period48000");check(s.phase==0&&s.resetPhase==0,"phase/reset0");
    check(s.increment==1.f/48000&&s.syncHertz==2,"free and120BPM frequency");
    s.phase=.75f;const auto phase=s.phase;check(applyModClockContext32(s,nullptr)==32,"null32frames");
    check(s.phase==phase&&s.timer.offsetFrames==32,"clock context does not render LFO");check(s.timer.tempoDirty==1,"null does not deliver tempo");
    ModSourceClock context;context.resync=1;context.seconds=1.25;context.quarterTicks=-12000;
    applyModClockContext32(s,&context);check(s.phase==.25f,"free resync seconds");check(s.timer.tempoDirty==0,"context delivers tempo");
    context.seconds=-1.25;resyncModClockPhase(s,&context);check(s.phase==.75f,"negative seconds floor fraction");
    s.phaseOffset=.25f;resyncModClockPhase(s,&context);check(s.phase==0,"free phase offset");
    auto a=s,b=s;context.playing=0;applyModClockContext32(a,&context);context.playing=1;applyModClockContext32(b,&context);
    check(a.phase==b.phase&&a.seekOriginTicks==b.seekOriginTicks&&a.timer.baseTicks==b.timer.baseTicks&&a.timer.offsetFrames==b.timer.offsetFrames,"playing ignored");
    prepareModClock(s,48000,1);check(!setModClockSynced(s,.5f,&context),"sync threshold strictly greater");
    check(setModClockSynced(s,1,&context),"sync changed");check(s.synced&&s.increment==2.f/48000,"sync120 increment");
    s.phase=.625f;check(!setModClockSynced(s,2,&context)&&s.phase==.625f,"duplicate sync does not reset");
    context.bpm=90;context.quarterTicks=-12000;applyModClockContext32(s,&context);check(s.phase==.75f,"sync negative tick modulo");
    check(s.syncHertz==1.5f&&s.increment==1.5f/48000,"sync90 increment");
    check(setModClockNoteIndex(s,0)&&s.periodTicks==2000,"private first note");check(setModClockNoteIndex(s,20)&&s.periodTicks==288000,"private last note");
    const auto before=s.periodTicks;check(!setModClockNoteIndex(s,21)&&s.periodTicks==before,"note bounds");
    check(setModClockNoteIndex(s,13)&&s.periodTicks==48000,"public default6 plus7");
    context.resync=0;context.bpm=1001;applyModClockContext32(s,&context);check(s.timer.bpm==1000,"BPM upper clamp");
    context.bpm=-1;applyModClockContext32(s,&context);check(s.timer.bpm==1,"BPM lower clamp");
    prepareModClock(s,48000,.69f);s.timer.offsetFrames=0xfffff0;s.timer.baseFrames=91;
    applyModClockContext32(s,nullptr);check(s.timer.offsetFrames==0&&s.timer.baseFrames==91+0x1000010,"24bit counter rebase");
    s.phase=.75f;s.resetPhase=.125f;resetModClockPhase(s);check(s.phase==.125f&&s.timer.baseFrames==91+0x1000010,"phase reset preserves clock");
    prepareModClock(s,44100,0);check(s.freeHertz==1&&s.sampleRate==44100&&s.timer.sampleRate==44100,"Fs preparation and zero frequency fallback");
    context={};context.bpm=90;context.seconds=.375;context.quarterTicks=12345;
    countAllocations=true;
    for(unsigned i=0;i<100000;++i){context.resync=std::uint8_t(i%17==0);applyModClockContext32(s,&context);
        setModClockFreeHertz(s,.69f+float(i%100)*.065f);setModClockSynced(s,float(i%7==0),&context);setModClockNoteIndex(s,i%21);}
    countAllocations=false;check(allocations==0&&deallocations==0,"RT zero allocation/deallocation");
    std::printf("{\"checks\":%u,\"failures\":%u,\"rt_blocks\":100000,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,allocations,deallocations);return failures?1:0;
}
