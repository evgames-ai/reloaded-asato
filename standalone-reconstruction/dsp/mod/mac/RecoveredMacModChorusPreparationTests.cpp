#include "RecoveredMacModChorusLifecycle.hpp"
#include "MacChorusPreparationVectors.hpp"
#include "mod/RecoveredModClock.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <limits>
namespace mc=reloaded::dsp::mod::mac;
namespace golden=mac_chorus_preparation_golden;
using Voice=mc::MacModChorusVoiceState;
using Runtime=mc::MacModChorusRuntimeState;
using Filter=mc::MacChorusFilterState;
using Block=std::array<float,32>;
static unsigned checks=0,failures=0;
static void check(bool value,const char* text){++checks;if(!value){++failures;std::fprintf(stderr,"FAIL %s\n",text);}}
template<class T>static T copy(const T& x){T y;std::memcpy(&y,&x,sizeof(T));return y;}
template<class T>static bool same(const T& x,const T& y){return std::memcmp(&x,&y,sizeof(T))==0;}
static float f(std::uint32_t w){float x;std::memcpy(&x,&w,4);return x;}
static std::uint32_t word(float x){std::uint32_t w;std::memcpy(&w,&x,4);return w;}
static bool exact(const Filter& s,const std::array<std::uint32_t,6>& v){
    return word(s.postScale)==v[0]&&word(s.b0)==v[1]&&word(s.b1)==v[2]
        &&word(s.b2)==v[3]&&word(s.a1)==v[4]&&word(s.a2)==v[5];
}
static Voice cold(){Voice s;std::memset(&s,0xa5,sizeof(s));check(mc::seedMacModChorusVoiceCold(s),"final cold voice seed accepted");return s;}
static Runtime selected(float rate=.37f,std::uint32_t mode=0){
    Runtime s;std::memset(&s,0xa5,sizeof(s));
    check(mc::prepareMacModChorusSourceSelected(48000.f,rate,.72f,-3.f,mode,s),"selected cold C lifecycle accepted");return s;
}
static void coldAndFilters(){
    auto s=cold();const auto& c=s.clock;
    check(c.sampleRate==48000.f&&c.tempo==120.&&c.freeHertz==1.f&&c.syncHertz==2.f
        &&word(c.increment)==0x37aec33eu&&c.phase==0.f&&c.phaseOffset==0.f&&c.synced==0
        &&c.periodTicks==48000,"final ctor clock includes later frequency refresh");
    check(s.timeline.rateScale==172800000u&&s.timeline.tempoScale==345600000u
        &&s.timeline.tempoDirty==1&&s.timeline.baseTicks==0&&s.timeline.baseFrames==0
        &&s.timeline.seekOriginTicks==0&&s.timeline.offsetFrames==0,"cold timeline exact");
    const std::array<float,6> shape{{s.shape.upScale,s.shape.downScale,s.shape.split,s.shape.leftSlope,s.shape.rightSlope,s.shape.blend}};
    const std::array<std::uint32_t,6> shapeWords{{0x40000000u,0x40000000u,0x3f0ccccdu,0x3f68ba2eu,0x3f8e38e4u,0u}};
    bool shapeExact=true;for(unsigned i=0;i<6;++i)shapeExact&=word(shape[i])==shapeWords[i];
    check(shapeExact,"literal Mac shape overrides exact");
    const auto& a=s.audio;
    check(a.intensity.delaySampleRate==48000.f&&word(a.intensity.baseDelayMilliseconds)==0x3dcccccdu
        &&word(a.intensity.depthDelayMilliseconds)==0x3dcccccdu
        &&a.intensity.negativeDelay==0&&a.intensity.centeredDelay==0,"cold delay uses distinct48k numerical rate");
    const std::array<const reloaded::dsp::mod::ModBlockRamp*,3> ramps{{&a.intensity.baseRamp,&a.intensity.depthRamp,&a.intensity.thirdRamp}};
    const std::array<std::array<std::uint32_t,6>,3> expected{{
        {{0x3dcccccdu,0x3fcbb7e4u,0x375b9c42u,0x3f000000u,0x4099999bu,0x35a0003eu}},
        {{0x40000000u,0x3da2f983u,0x398938ecu,0x3f000000u,0x4099999bu,0x35a0003eu}},
        {{0x42c80000u,0x3ad09b89u,0x3c53b1eau,0x3f000000u,0u,0x35a0003eu}}}};
    for(unsigned n=0;n<3;++n){
        const auto& r=*ramps[n];const std::array<float,6> values{{r.configuration,r.coefficient,r.factor,r.current,r.target,r.epsilon}};
        bool ok=r.active==1u;for(unsigned i=0;i<6;++i)ok&=word(values[i])==expected[n][i];
        check(ok,"all cold ramp setup/endpoint/target/epsilon/active words exact");
    }
    for(const auto* g:{&a.wet,&a.dry})check(g->current==0.f&&g->increment==0.f&&g->target==0.f&&g->previous==0.f
        &&word(g->factor)==0x3bda740du&&word(g->positiveStep)==0x3bda740du&&word(g->negativeStep)==0xbbda740du,"Mac gains retain distinct one-bit step");
    check(word(a.shapeScale)==0x3f883f71u&&word(a.saturationBaseline)==0x3ef55f3au,"literal shape and saturation normalizers exact");
    check(a.delay.coefficients==std::array<float,6>{{1,0,0,1,0,0}}&&a.delay.feedback==0.f
        &&a.delay.capacities==std::array<std::uint32_t,4>{{4096,4096,4096,4096}}
        &&a.delay.cursors==std::array<std::uint32_t,4>{}
        &&std::all_of(a.delay.ring.begin(),a.delay.ring.end(),[](float v){return word(v)==0u;})
        &&a.delay.history==std::array<float,8>{},"fixed inline delay fully initialized without native allocation");
    for(const auto& fixture:golden::cases){
        auto before=copy(s.audio);s.audio.highpass.history={1,2};s.audio.highShelf.history={3,4};
        s.audio.inputLowpass.history={5,6};s.audio.outputLowpass.history={7,8};
        before=copy(s.audio);
        check(mc::prepareMacModChorusFilters(s.audio,f(fixture.fs)),"four filter preparation at fixed session rate");
        const std::array<const Filter*,4> filters{{&s.audio.highpass,&s.audio.highShelf,&s.audio.inputLowpass,&s.audio.outputLowpass}};
        for(unsigned i=0;i<4;++i)check(exact(*filters[i],fixture.filters[i])&&filters[i]->history==std::array<float,2>{},"Fraction/RN32 filter coefficient and postscale fixture exact; history reset");
        before.highpass=s.audio.highpass;before.highShelf=s.audio.highShelf;
        before.inputLowpass=s.audio.inputLowpass;before.outputLowpass=s.audio.outputLowpass;
        check(same(before,s.audio),"filter preparation preserves every other audio byte");
    }
}
static void warmAndRejection(){
    auto s=cold();s.clock.tempo=111.;s.clock.synced=1;s.clock.periodTicks=4500;
    s.clock.freeHertz=0.f;s.clock.phase=.87f;s.clock.phaseOffset=.125f;
    s.timeline.baseTicks=1000;s.timeline.baseFrames=200;s.timeline.offsetFrames=-33;s.timeline.seekOriginTicks=19;
    s.audio.delay.cursors={17,29,45,63};s.audio.delay.ring.fill(.75f);s.audio.delay.history.fill(.25f);
    auto original=copy(s);
    check(mc::prepareMacModChorusVoice(s,96000.f),"warm numerical prepare96k accepted");
    check(s.clock.sampleRate==96000.f&&s.clock.freeHertz==1.f
        &&word(s.clock.syncHertz)==word(float(111./(4500.*.00125)))
        &&word(s.clock.increment)==word(float(111./(4500.*.00125))/96000.f)
        &&s.clock.phase==.125f,"warm clock uses direct sync and phase offset");
    check(s.timeline.baseTicks==934&&s.timeline.baseFrames==167&&s.timeline.offsetFrames==0
        &&s.timeline.rateScale==345600000u&&s.timeline.tempoScale==345600000u
        &&s.timeline.tempoDirty==1&&s.timeline.seekOriginTicks==19,"old negative timeline rebased before new sample-rate scale");
    check(s.audio.delay.cursors==original.audio.delay.cursors&&s.audio.delay.capacities==original.audio.delay.capacities
        &&s.audio.delay.history==std::array<float,8>{}
        &&std::all_of(s.audio.delay.ring.begin(),s.audio.delay.ring.end(),[](float x){return word(x)==0u;}),"warm clear preserves cursor positions and capacities");
    check(same(s.audio.intensity,original.audio.intensity)&&same(s.audio.wet,original.audio.wet)
        &&same(s.audio.dry,original.audio.dry)&&same(s.shape,original.shape)
        &&s.audio.intensity.delaySampleRate==48000.f,"warm96k preserves48k delay, ramps, gains and shape");
    auto rawPhase=copy(s);rawPhase.clock.phaseOffset=-.25f;
    check(mc::prepareMacModChorusVoice(rawPhase,44100.f)&&word(rawPhase.clock.phase)==word(-.25f),
        "warm phase reset copies finite offset without clamp or wrap");
    for(float bad:{0.f,-1.f,std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),2000000.f}){
        auto q=copy(s),before=copy(q);check(!mc::prepareMacModChorusVoice(q,bad)&&same(q,before),"invalid warm rate rolls back all bytes");
        auto a=copy(s.audio),ab=copy(a);check(!mc::prepareMacModChorusFilters(a,bad==2000000.f?std::numeric_limits<float>::min():bad)&&same(a,ab),"invalid filter preparation preserves audio bytes");
    }
    for(unsigned failure=0;failure<7;++failure){
        auto q=copy(s);
        if(failure==0)q.timeline.rateScale=0;
        if(failure==1){q.timeline.baseTicks=std::numeric_limits<std::int64_t>::max();q.timeline.offsetFrames=33;}
        if(failure==2){q.timeline.baseFrames=std::numeric_limits<std::int64_t>::max();q.timeline.offsetFrames=33;}
        if(failure==3)q.audio.delay.capacities[2]=2048;
        if(failure==4)q.audio.delay.cursors[0]=4096;
        if(failure==5)q.clock.phaseOffset=std::numeric_limits<float>::quiet_NaN();
        if(failure==6)q.clock.periodTicks=0;
        const auto before=copy(q);check(!mc::prepareMacModChorusVoice(q,44100.f)&&same(q,before),"late warm failure preserves full ring, timeline and state");
    }
}
static void controlsAndAudio(){
    auto a=selected(),b=selected(.91f,1u);
    check(a.mix.mode==0u&&a.voice.audio.wet.current==0.f&&a.voice.audio.dry.current==0.f
        &&a.voice.audio.wet.target>0.f&&a.voice.audio.dry.target>0.f
        &&word(a.voice.audio.wet.factor)==0x3bda740du,"selected lifecycle derives targets without snapping gains");
    check(b.mix.mode==1u&&word(b.voice.audio.dry.target)==0u&&b.voice.audio.wet.target==b.mix.vibratoLevel,"vibrato selects wet-only target");
    a.voice.audio.wet.current=.25f;a.voice.audio.wet.target=.875f;
    check(mc::setMacModChorusMixMode(a,1u)&&a.voice.audio.wet.previous==.25f
        &&a.voice.audio.wet.target==a.mix.vibratoLevel,"mix retarget uses current rather than previous target");
    a.voice.audio.dry.target=-0.f;a.voice.audio.dry.factor=std::numeric_limits<float>::quiet_NaN();
    const auto dry=copy(a.voice.audio.dry);
    check(mc::setMacModChorusMixMode(a,1u)&&same(dry,a.voice.audio.dry),"equal signed-zero target skips unrelated gain reads and preserves bits");
    for(unsigned failure=0;failure<7;++failure){
        auto q=selected();const auto before=copy(q);bool ok=true;
        if(failure==0)ok=mc::setMacModChorusMixMode(q,2u);
        if(failure==1)ok=mc::setMacModChorusLevel(q,5u,0.f);
        if(failure==2)ok=mc::setMacModChorusLevel(q,6u,std::numeric_limits<float>::quiet_NaN());
        if(failure==3)ok=mc::setMacModChorusLevel(q,8u,10000.f);
        if(failure==4)ok=mc::setMacModChorusScalarParameter(q,0u,1.01f);
        if(failure==5)ok=mc::setMacModChorusScalarParameter(q,3u,-.1f);
        if(failure==6)ok=mc::prepareMacModChorusSourceSelected(48000.f,.5f,.5f,25.f,0u,q);
        check(!ok&&same(q,before),"invalid scalar/mix/level/selected preparation is transactional");
    }
    a=selected(.12f);b=selected(.91f);
    reloaded::dsp::mod::ModSourceClock context{};context.bpm=123.;context.resync=1;
    bool audioValid=true,different=false;
    for(unsigned block=0;block<256;++block){
        Block l{},r{};for(unsigned i=0;i<32;++i)l[i]=.02f*std::sin(float(block*32+i)*.031f);r=l;
        audioValid&=mc::processMacModChorusRuntimeBlock32(l.data(),a,&context)
            &&mc::processMacModChorusRuntimeBlock32(r.data(),b,&context);
        different|=!same(l,r);
        audioValid&=std::all_of(l.begin(),l.end(),[](float v){return std::isfinite(v);});
        context.resync=0;context.seconds+=32./48000.;
    }
    check(audioValid&&different,"prepared local Mac voices produce finite rate-dependent PCM");
    check(a.voice.timeline.offsetFrames==8192&&b.voice.timeline.offsetFrames==8192,"lifecycle composition consumes one context32 step per block");
    auto previous=copy(a);Block out{};out.fill(.125f);const auto input=out;
    a.voice.audio.delay.capacities[0]=0;previous=copy(a);
    check(!mc::processMacModChorusRuntimeBlock32(out.data(),a,&context)&&same(a,previous)&&same(out,input),"audio failure preserves complete runtime and PCM");
}
int main(){coldAndFilters();warmAndRejection();controlsAndAudio();
    std::printf("Mac Chorus preparation: %u checks, %u failures; 96 independent filter/postscale words; no native PCM admission\n",checks,failures);
    return failures?1:0;
}
