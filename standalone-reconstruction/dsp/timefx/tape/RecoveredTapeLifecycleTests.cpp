#include "RecoveredTapeLifecycle.hpp"
#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>
#include <vector>
using namespace reloaded::dsp::timefx::tape;
using reloaded::dsp::RecoveredFilterType;
static unsigned checks=0,failures=0,allocations=0,deallocations=0;
static bool track=false;
void* operator new(std::size_t n){if(track)++allocations;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
static void check(bool ok,const char* name){++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",name);}}
template<class T>static bool equal(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
static void store(std::uint8_t* p,unsigned offset,float value){std::memcpy(p+offset,&value,4);}
struct Fixture {
    TapeCoreState core{};TapeSaturationArena arena{};std::array<TapeFractionalReader,4> readers{};
    std::vector<float> samples;
    explicit Fixture(float rate):samples(240032,.25f){
        const auto count=32-static_cast<std::int32_t>((rate*-2500.f)*.001f);
        core.ring={samples.data(),count,rate,17,0x76543210};core.tail=0x12345678;
        resetTapeSaturation(core.saturation,arena,rate,4.f);
        resetRecoveredTapeWowFlutter(core.modulation,rate,.8f,.64f);resetTapeGate(core.gate,-103);
        prepareTapeMonoBand(core.filters.bands[0],rate,RecoveredFilterType::lowpassSecond,6000,.707f,1,1,-3);
        prepareTapeMonoBand(core.filters.bands[1],rate,RecoveredFilterType::highpassSecond,150,.707f,1,1,2);
        for(unsigned i=0;i<4;++i){
            auto& r=readers[i];prepareTapeFractionalReader(r,core.ring,rate,85.f+float(i));
            r.lastMilliseconds=72.f+float(i)*.5f;r.currentMilliseconds=73.f+float(i)*.25f;
            r.upTime=.17f+float(i)*.01f;r.downTime=.29f+float(i)*.02f;r.opaqueFlag=0x92345000+i;core.readers[i]=&r;
            auto& h=core.heads[i];h.parameters.fill(0xa5);store(h.parameters.data(),0x30,.25f+float(i)*.125f);store(h.parameters.data(),0x70,-75.f+float(i)*50.f);
            h.pan=-80;h.level=.1f;h.left={48000,13,.1f+float(i)*.1f,.9f,83};h.right={48000,19,.2f+float(i)*.1f,.8f,77};
        }
        for(auto& band:core.filters.bands){band.filter.history={.1f,.2f,.3f,.4f};band.gain={rate*.5f,17,.6f,.9f,120};}
        auto& m=core.modulation.model;m.wowTableIndex=123;m.flutterTableIndex=456;m.wowPhase=12;m.flutterPhase=24;m.wowPointIndex=3;
        m.wowPoints={.7f,.8f,-.9f,.6f};m.phaseIncrement=1.75f;m.wowGain=.4f;
        for(auto& f:m.filters)f.history={.11f,.22f,.33f,.44f};core.modulation.writeIndex=15;core.modulation.ringStorage.fill(.4f);
        auto& s=core.saturation;s.dirty=0x5a3c1200;s.startupBlocks=37;s.padding16c=0x66eeaa99;
        s.wet={rate,23,.7f,.8f,99};s.dry={rate,29,.3f,.2f,105};s.inputGain=.6f;s.outputGain=1.4f;
        s.follower.rate=91;s.follower.envelope=.35f;s.follower.last=.123f;s.follower.attackMilliseconds=2200;s.follower.releaseMilliseconds=5400;
        s.follower.attackCoefficient=.333f;s.follower.releaseCoefficient=.777f;s.dcFilter[0]=.15f;s.dcFilter[1]=.27f;
        s.drive=3.1f;s.previousDrive=2.7f;s.dcTarget=.7f;s.dcCurrent=.9f;
        for(unsigned i=0;i<arena.values.size();++i)arena.values[i]=float(i)*.001f;
        core.gate.fastPower=.2f;core.gate.slowPower=.3f;core.gate.envelope=.4f;core.feedback.fill(.35f);
        core.feedbackGain={rate,15,.3f,.5f,72};
    }
};
using Mask=std::array<bool,sizeof(TapeCoreState)>;
static void allow(Mask& m,unsigned off,unsigned bytes){for(unsigned i=off;i<off+bytes;++i)m[i]=true;}
static Mask prepareMask(){Mask m{};allow(m,0x1418,12);allow(m,0x630,4);allow(m,0x63c,8);allow(m,0x648,12);allow(m,0x658,0xc8);
    allow(m,0x7b8,4);allow(m,0x7c8,768*4);allow(m,0x59c,1);allow(m,0x4f8,4);allow(m,0x4d0,4);allow(m,0x4d8,12);allow(m,0x4e4,4);allow(m,0x4ec,12);
    for(unsigned base:{0x40u,0x1e8u}){allow(m,base+0x17c,4);allow(m,base+0x184,12);allow(m,base+0x140,4);allow(m,base+0x158,36);}
    for(unsigned i=0;i<4;++i){const auto base=0x1428+i*0xb8;allow(m,base+0xb0,8);allow(m,base+0x94,8);allow(m,base+0xa8,8);}allow(m,0x1740,128);return m;}
static Mask resetMask(){Mask m{};allow(m,0x1740,128);allow(m,0x1418,12);allow(m,0x7b8,4);allow(m,0x7c8,768*4);allow(m,0x45c,24);
    for(unsigned base:{0x40u,0x1e8u}){allow(m,base+0x184,4);allow(m,base+0x18c,4);allow(m,base+0x16c,16);}
    for(unsigned i=0;i<4;++i){const auto base=0x1428+i*0xb8;allow(m,base+0x90,4);allow(m,base+0x98,4);allow(m,base+0xa4,4);allow(m,base+0xac,4);}return m;}
static bool onlyAllowed(const TapeCoreState& a,const TapeCoreState& b,const Mask& mask){
    const auto* x=reinterpret_cast<const unsigned char*>(&a);const auto* y=reinterpret_cast<const unsigned char*>(&b);
    for(unsigned i=0;i<mask.size();++i)if(x[i]!=y[i]&&!mask[i]){std::fprintf(stderr,"Unexpected byte write at Core+%x\n",i);return false;}return true;
}
int main(){
    for(float rate:{22050.f,44100.f,48000.f,88200.f,96000.f}){
        Fixture f(rate);auto before=f.core;auto arena=f.arena;auto readers=f.readers;
        check(canPrepareTapeCoreNoAllocation(f.core,rate),"valid matched storage");check(prepareTapeCoreNoAllocation(f.core,f.arena,rate),"prepare accepted");
        check(onlyAllowed(before,f.core,prepareMask()),"prepare original write-mask");check(equal(arena,f.arena),"prepare preserves entire arena");
        check(f.core.modulation.model.wowTableIndex==123&&f.core.modulation.model.flutterTableIndex==456,"prepare preserves random table positions");
        check(f.core.modulation.model.wowPhase==0&&f.core.modulation.model.flutterPhase==0&&f.core.modulation.model.wowPointIndex==0,"prepare resets phases/point cursor");
        check(f.core.saturation.dirty==0x5a3c1201&&f.core.saturation.startupBlocks==0,"prepare low-byte dirty/deferred startup");
        check(f.core.saturation.wet.current==0&&f.core.saturation.dry.current==1&&f.core.saturation.wet.milliseconds==23&&f.core.saturation.dry.milliseconds==29,"prepare wet/dry snap preserves times");
        bool continuity=true;for(unsigned i=0;i<4;++i){auto expected=readers[i];expected.sampleRate=expected.sampleRateCopy=rate;expected.upCoefficient=1/(rate*expected.upTime);expected.downCoefficient=1/(rate*expected.downTime);
            continuity=continuity&&equal(expected,f.readers[i])&&f.core.heads[i].left.current==before.heads[i].left.current&&f.core.heads[i].right.current==before.heads[i].right.current;}
        check(continuity,"prepare reader continuity and head currents");check(f.core.ring.writeIndex==17&&equal(f.core.feedbackGain,before.feedbackGain),"prepare preserves echo cursor and feedback ramp");
        check(std::all_of(f.samples.begin(),f.samples.begin()+f.core.ring.size,[](float x){return x==0;}),"prepare clears echo storage");
    }
    {
        Fixture f(48000);auto before=f.core;auto arena=f.arena;auto readers=f.readers;resetTapeCoreSource(f.core,f.arena);
        check(onlyAllowed(before,f.core,resetMask()),"reset original write-mask");check(equal(f.core.modulation.model,before.modulation.model),"reset preserves full wow/flutter model");
        check(equal(arena,f.arena)&&equal(readers,f.readers),"reset preserves arena/readers");
        check(f.core.saturation.dirty==before.saturation.dirty&&f.core.saturation.startupBlocks==37&&equal(f.core.saturation.wet,before.saturation.wet)&&equal(f.core.saturation.dry,before.saturation.dry),"reset preserves saturation startup/ramps");
        check(f.core.saturation.follower.rate==60&&f.core.saturation.follower.envelope==0&&f.core.saturation.follower.last==.123f,"reset follower rate/envelope only");
        check(f.core.saturation.follower.attackCoefficient!=.333f&&f.core.saturation.follower.releaseCoefficient!=.777f,"reset refreshes follower coefficients");
        check(equal(f.core.saturation.dcFilter,before.saturation.dcFilter)&&equal(f.core.feedbackGain,before.feedbackGain)&&f.core.ring.writeIndex==17,"reset preserves DC/cursor/feedback gain");
        bool snapped=true;for(auto& h:f.core.heads)snapped=snapped&&h.left.current==h.left.target&&h.right.current==h.right.target&&h.left.remaining==0&&h.right.remaining==0;
        check(snapped,"reset snaps eight head gains");
    }
    {
        Fixture f(48000);auto before=f.core;auto arena=f.arena;auto readers=f.readers;
        check(!canPrepareTapeCoreNoAllocation(f.core,44100)&&!prepareTapeCoreNoAllocation(f.core,f.arena,44100),"rate mismatch rejected before mutation");
        check(equal(before,f.core)&&equal(arena,f.arena)&&equal(readers,f.readers)&&f.samples[17]==.25f,"rejection leaves storage/state untouched");
        f.core.readers[2]=nullptr;before=f.core;check(!prepareTapeCoreNoAllocation(f.core,f.arena,48000)&&equal(before,f.core),"invalid reader rejected before mutation");
    }
    {
        Fixture f(48000);track=true;bool ok=true;for(unsigned i=0;i<128;++i){ok=ok&&prepareTapeCoreNoAllocation(f.core,f.arena,48000);resetTapeCoreSource(f.core,f.arena);}track=false;
        check(ok,"repeated matched prepare/reset");check(allocations==0&&deallocations==0,"RT zero allocations/deallocations");
    }
    std::printf("{\"checks\":%u,\"failures\":%u,\"rt_prepare_reset_pairs\":128,\"allocations\":%u,\"deallocations\":%u}\n",checks,failures,allocations,deallocations);return failures?1:0;
}
