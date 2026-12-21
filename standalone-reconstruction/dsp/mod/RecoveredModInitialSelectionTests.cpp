#include "RecoveredModInitialSelection.hpp"
#include "RecoveredModChorusLifecycle.hpp"
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <vector>
using namespace reloaded::dsp;
using namespace reloaded::dsp::mod;
namespace {
unsigned checks=0,failures=0,allocations=0,deallocations=0;bool track=false;
void check(bool okay,const char* name){++checks;if(!okay){++failures;std::fprintf(stderr,"FAIL %s\n",name);}}
std::uint32_t bits(float x){std::uint32_t b;std::memcpy(&b,&x,4);return b;}
struct ObservedInitialModelCheckpoint {
    std::uint32_t samples;
    std::array<std::uint32_t,7> mode;
    std::array<std::uint32_t,3> selection;
    std::array<std::uint32_t,10> gains;
};
#include "RecoveredModInitialSelectionObserved.inc"
ObservedInitialModelCheckpoint packet(const ModMonoState&s,std::uint32_t samples){
    ObservedInitialModelCheckpoint p{};p.samples=samples;const auto&m=s.publicParameters[5];
    p.mode={m.mode,bits(m.target),bits(m.current),m.dirty,m.steps,m.remaining,bits(m.increment)};
    p.selection={s.requestedModel,s.currentModel,s.modelPending};
    for(unsigned i=0;i<2;++i){const auto&g=s.modelFade[i];const unsigned j=i*5;
        p.gains[j]=bits(s.modelFadeTiming.sampleRate);p.gains[j+1]=bits(s.modelFadeTiming.smoothingMilliseconds);
        p.gains[j+2]=bits(g.current);p.gains[j+3]=bits(g.target);p.gains[j+4]=bits(g.remainingSamples);
    }return p;
}
void equalObserved(const ModMonoState&s,const ObservedInitialModelCheckpoint& expected){
    const auto actual=packet(s,expected.samples);
    check(actual.mode==expected.mode,"retained public Mode kind/target/current/dirty/steps/remaining/increment bits");
    check(actual.selection==expected.selection,"retained requested/current/pending fields");
    check(actual.gains==expected.gains,"retained model timing/current/target/float-countdown bits");
}
void ownBlock(ModMonoState&s,ModClockState&c){std::array<float,32> x{};processModMonoClockedBlock32(x.data(),s,c,nullptr);}
template<class T>std::array<unsigned char,sizeof(T)> bytes(const T& value){std::array<unsigned char,sizeof(T)> result;std::memcpy(result.data(),&value,sizeof(value));return result;}
}
void*operator new(std::size_t n){if(track)++allocations;if(auto*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void*operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void*p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void*p)noexcept{::operator delete(p);}
void operator delete(void*p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void*p,std::size_t)noexcept{::operator delete(p);}
int main(){
    const ModMonoControls observedFixture{.5f,.5f,2.f,0.f,0.f};
    ModMonoState s;ModClockState clock;
    check(prepareModMonoSourceInitial48k(observedFixture,s,clock),"valid observed-profile controls");
    equalObserved(s,observedInitialModelCheckpoints[0]);
    for(unsigned block=0;block<4;++block)ownBlock(s,clock);
    equalObserved(s,observedInitialModelCheckpoints[1]);
    for(unsigned block=0;block<4;++block)ownBlock(s,clock);
    equalObserved(s,observedInitialModelCheckpoints[2]);
    // Clock was not read by OBS03. This is only an own regression of the
    // existing inactive-model branch; no observed phase equivalence claim.
    check(clock.phase==0.f&&clock.timer.offsetFrames==0&&s.chorus.frequency==1.f,"own inactive Chorus clock is not advanced");

    ModMonoState legacy;prepareModMono(48000.f,observedFixture,legacy);
    check(legacy.currentModel==1&&legacy.requestedModel==1&&legacy.modelPending==0&&legacy.modelFade[1].current==1.f,"legacy selected-control API remains immediate");
    check(legacy.publicParameters[5].increment==0.f,"legacy public-ramp preparation remains intact");
    for(unsigned mode=0;mode<3;++mode)for(unsigned bypass=0;bypass<2;++bypass){
        ModMonoControls c{.23f,.67f,float(mode),-8.f,float(bypass)};
        check(prepareModMonoSourceInitial48k(c,s,clock),"valid mode/bypass controls");
        check(s.currentModel==0&&s.requestedModel==(mode?1u:0u)&&s.modelPending==(mode?1u:0u),"source cold one-hot before selected Mode delivery");
        check(s.modelFade[0].current==1.f&&s.modelFade[0].target==(mode?0.f:1.f)&&s.modelFade[0].remainingSamples==(mode?2400.f:0.f),"50ms target derived by smoother");
        check(s.modelFade[1].current==0.f&&s.modelFade[1].target==0.f&&s.modelFade[1].remainingSamples==0.f,"source model1 starts silent");
        const auto&m=s.publicParameters[5];check(m.target==float(mode)&&m.current==float(mode)&&m.dirty==0&&m.steps==0&&m.remaining==0&&m.increment==float(mode),"setter then force preserves derived initial Mode increment");
        ModChorusState standalone;ModClockState standaloneClock;
        prepareModChorusSourceSelected(48000.f,c.rate,c.intensity,c.outputDb,mode==2?1u:0u,standalone,standaloneClock);
        check(std::memcmp(&s.chorus,&standalone,sizeof(standalone))==0,"existing source Chorus preparation reused unchanged");
        check(clock.phase==standaloneClock.phase&&clock.freeHertz==standaloneClock.freeHertz&&clock.timer.offsetFrames==standaloneClock.timer.offsetFrames,"no separate clock/phase adjustment");
    }
    for(unsigned mode=1;mode<3;++mode){
        auto c=observedFixture;c.mode=float(mode);check(prepareModMonoSourceInitial48k(c,s,clock),"own transition profile");
        for(unsigned i=0;i<4;++i)ownBlock(s,clock);
        const auto before=s.modelFade[0];
        for(unsigned i=0;i<8;++i)setModMonoControls(c,s);
        advanceModMonoParameters(s);
        check(s.currentModel==0&&s.requestedModel==1&&s.modelPending==1&&bytes(before)==bytes(s.modelFade[0]),"identical snapshots do not restart/commit model fade");
        unsigned blocks=4;while(s.currentModel==0&&blocks<1000){ownBlock(s,clock);++blocks;}
        check(blocks*32==2400&&s.currentModel==1&&s.modelPending==0&&s.modelFade[1].target==1.f&&s.modelFade[1].remainingSamples==2400.f,"own source transition completion derived from50ms");
    }

    check(prepareModMonoSourceInitial48k(observedFixture,s,clock),"prepare before invalid-domain tests");
    for(unsigned i=0;i<100;++i)ownBlock(s,clock);
    std::vector<ModMonoControls> invalid;
    for(unsigned field=0;field<5;++field)for(float value:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()}){
        auto c=observedFixture;switch(field){case 0:c.rate=value;break;case 1:c.intensity=value;break;case 2:c.mode=value;break;case 3:c.outputDb=value;break;case 4:c.bypass=value;break;}invalid.push_back(c);
    }
    auto add=[&](unsigned field,float value){auto c=observedFixture;switch(field){case 0:c.rate=value;break;case 1:c.intensity=value;break;case 2:c.mode=value;break;case 3:c.outputDb=value;break;case 4:c.bypass=value;break;}invalid.push_back(c);};
    for(float value:{-.01f,1.01f}){add(0,value);add(1,value);}for(float value:{-1.f,.5f,1.5f,2.01f,3.f})add(2,value);
    for(float value:{-24.01f,24.01f})add(3,value);for(float value:{-1.f,.5f,2.f})add(4,value);
    for(const auto&c:invalid){const auto beforeState=bytes(s);const auto beforeClock=bytes(clock);
        check(!prepareModMonoSourceInitial48k(c,s,clock)&&bytes(s)==beforeState&&bytes(clock)==beforeClock,"invalid control rejected before state/clock mutation");
    }
    s.controls=invalid[0];const auto aliasBefore=bytes(s);const auto clockBefore=bytes(clock);
    check(!prepareModMonoSourceInitial48k(s.controls,s,clock)&&bytes(s)==aliasBefore&&bytes(clock)==clockBefore,"invalid aliased controls leave every byte untouched");
    s.controls=observedFixture;check(prepareModMonoSourceInitial48k(s.controls,s,clock),"valid controls aliased into warm state");equalObserved(s,observedInitialModelCheckpoints[0]);
    for(unsigned i=0;i<100;++i)ownBlock(s,clock);
    s.modelFade[0].current=std::numeric_limits<float>::quiet_NaN();clock.phase=std::numeric_limits<float>::quiet_NaN();
    check(prepareModMonoSourceInitial48k(observedFixture,s,clock),"valid cold recovery replaces own invalid histories");equalObserved(s,observedInitialModelCheckpoints[0]);
    check(clock.phase==0.f&&clock.freeHertz==1.f,"cold recovery uses existing clock constructor, no fitted offset");
    for(float rate:{0.f,1.f})for(float intensity:{0.f,1.f})for(float output:{-24.f,24.f}){
        auto c=observedFixture;c.rate=rate;c.intensity=intensity;c.outputDb=output;
        check(prepareModMonoSourceInitial48k(c,s,clock),"inclusive finite native range endpoints");
    }
    track=true;bool rt=true;
    for(unsigned i=0;i<128;++i){const ModMonoControls c{float(i%17)/16.f,float(i%9)/8.f,float(i%3),float(int(i%49)-24),float(i%2)};
        rt=prepareModMonoSourceInitial48k(c,s,clock)&&rt;for(unsigned j=0;j<8;++j)ownBlock(s,clock);
    }
    track=false;check(rt&&allocations==0&&deallocations==0,"cold prepare and1024own blocks zero heap");
    std::printf("{\"schema\":\"own-mod-initial-selection-fields-v1\",\"passed\":%s,\"checks\":%u,\"failures\":%u,\"retained_checkpoints\":3,\"retained_semantic_words\":60,\"retained_samples\":[0,128,256],\"original_executed\":false,\"reference_audio_opened_or_compared\":false,\"audio_admission\":false,\"rt_preparations\":128,\"rt_blocks\":1024,\"allocations\":%u,\"deallocations\":%u}\n",failures?"false":"true",checks,failures,allocations,deallocations);
    return failures?1:0;
}
