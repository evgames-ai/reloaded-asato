#include "PreparedMixedAmpTestSupport.hpp"
#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <atomic>
#include <chrono>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared mixed tests require Apple ARM64.
#endif
namespace {
using namespace preparedMixedTest;
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0,references=0,rejections=0,events=0;
const char* phase="start";
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
std::uint32_t bits(float f){std::uint32_t x;std::memcpy(&x,&f,4);return x;}
float f32(std::uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
void expect(bool ok,const char* message){++checks;if(!ok){++failures;
    if(failures<24)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
void compareBytes(const void* a,const void* b,std::size_t n,const char* message){
    const bool equal=std::memcmp(a,b,n)==0;expect(equal,message);
    if(!equal&&failures<24){const auto* x=static_cast<const unsigned char*>(a);
        const auto* y=static_cast<const unsigned char*>(b);
        for(std::size_t i=0;i<n;++i)if(x[i]!=y[i]){std::fprintf(stderr," first differing byte %zu: actual=%02x expected=%02x\n",i,x[i],y[i]);break;}}
}
bool process(Fixture& f){countHeap=true;
    const bool ok=mac::processPreparedMixedAmpBlock32(f.audio.value.data(),modelData,f.state.value,f.work.value);
    countHeap=false;++blocks;return ok;}
bool event(Fixture& f,unsigned id,float v){countHeap=true;
    const bool ok=mac::setPreparedMixedAmpTarget(f.state.value,static_cast<pe::AmpParameterId>(id),v);
    countHeap=false;++events;return ok;}
void referenceEvent(mac::PreparedMixedAmpState& s,unsigned id,float v){
    if(id>=5&&id<=12)require(mac::setPublicNativePhysicalTarget(s.starOwner,id,v));
    else pe::setAmpParameterTarget(s.otherPublic[id<5?id:id-8],v);
}
void eventBoth(Fixture& actual,Fixture& expected,unsigned id,float v){
    expect(event(actual,id,v),"physical event accepted");referenceEvent(expected.state.value,id,v);
    compareBytes(&actual.state.value,&expected.state.value,sizeof(actual.state.value),"event reaches exactly its unique owner");
}
void multiply(float* samples,float gain){for(unsigned i=0;i<32;++i)samples[i]=gain*samples[i];}
// Explicit OWN reference composition. PE active bodies retain old own branch
// arithmetic; routing is written here, not delegated to the new driver/router.
// The already qualified Owner/Active and PE leaves remain dependencies.
bool reference(std::array<float,32>& audio,mac::PreparedMixedAmpState& s){
    for(unsigned id=0;id<24;++id){
        if(id>=5&&id<=12)continue;
        float v;if(!pe::advanceAmpParameterBlock(s.otherPublic[id<5?id:id-8],v))continue;
        switch(id){
            case 0:s.cleanControls.volume=v;break;case 1:s.cleanControls.bass=v;break;
            case 2:s.cleanControls.cut=v;break;case 3:s.cleanControls.master=v;break;
            case 4:pe::setD30MonoOutputDecibels(v,s.clean);break;
            case 13:pe::setAmpParameterTarget(s.leadMaster,v);break;
            case 14:s.leadControls.presence=v;break;case 15:s.leadControls.bright=v;break;
            case 16:s.leadControls.shift=v;break;case 17:s.leadControls.gain=v;break;
            case 18:s.leadControls.bass=v;break;case 19:s.leadControls.middle=v;break;
            case 20:s.leadControls.treble=v;break;case 21:s.leadControls.volume=v;break;
            case 22:pe::setLeadMonoOutputDecibels(v,s.lead);break;
            case 23:if(!mac::requestMacAmpModel(v,s.router))return false;break;
        }
    }
    float value;if(pe::advanceAmpParameterBlock(s.leadMaster,value))s.leadControls.master=value;
    pe::setD30MonoControls(s.cleanControls,s.clean);pe::setLeadMonoControls(s.leadControls,s.lead);
    pe::updateD30Condition(s.clean.controls,pe::d30ModelData(),s.clean.neural);
    const std::array<bool,3> category{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    pe::updateLeadFrontCondition(s.lead.frontControls,category,s.lead.front);
    pe::updateLeadBackCondition(s.lead.backControls,s.lead.back);
    pe::updateLeadAlternateFrontCondition(s.lead.frontControls,category,s.lead.alternateFront);
    pe::updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    if(!mac::advanceOwner32(s.starOwner,modelData,s.starNeural))return false;
    std::array<std::array<float,32>,3> branch{{audio,audio,audio}};
    for(unsigned i=0;i<3;++i)reloaded::dsp::processRingDelayBlock32(branch[i].data(),s.router.alignment[i]);
    if(s.router.currentModel==0){auto* b=branch[0].data();auto& c=s.clean;
        multiply(b,pe::pow10ForAudio(-.75f));
        pe::updateD30Condition(c.controls,pe::d30ModelData(),c.neural);
        pe::processD30NeuralBlock32(b,b,c.neural);
        multiply(b,c.compensationGain);multiply(b,pe::pow10ForAudio(.05f));
        reloaded::dsp::processGainBlock32(b,c.outputGain);reloaded::dsp::processGainBlock32(b,c.polarityGain);
    }else if(s.router.currentModel==1){auto& o=s.starOwner;
        if(!mac::processStarActiveBlock32(branch[1].data(),branch[1].data(),o.nativeCurrent,
            o.compensationLinear,modelData,s.starNeural,o.outputGain,o.polarityGain))return false;
    }else pe::processLeadMonoBlock32(branch[2].data(),s.lead);
    for(unsigned i=0;i<3;++i)mac::processMonoGainBlock32(branch[i].data(),s.router.modelFade[i]);
    for(unsigned i=0;i<32;++i){float sum=0.f;sum=sum+branch[0][i];sum=sum+branch[1][i];sum=sum+branch[2][i];audio[i]=sum;}
    auto& r=s.router;const auto& fade=r.modelFade[r.currentModel];
    if(r.currentModel!=r.requestedModel&&(std::fabs(fade.target-fade.current)<=0x1.4f8b58p-17f||fade.remainingSamples<=0.f)){
        r.currentModel=r.requestedModel;r.pending=0;
        if(mac::setMacGainLinearTarget(r.modelFade[r.currentModel],r.fadeTiming[r.currentModel],1.f)==mac::GainControlUpdate::rejected)return false;
    }
    ++references;return true;
}
void compare(Fixture& actual,Fixture& expected,std::uint64_t mode){
    countHeap=true;const bool ref=reference(expected.audio.value,expected.state.value);countHeap=false;
    const bool ok=process(actual);expect(ref&&ok,"finite prepared reference and driver both accept");
    if(ref&&ok){
        compareBytes(&actual.state.value,&expected.state.value,sizeof(actual.state.value),"all33352 State bytes match explicit leaf composition");
        compareBytes(actual.audio.value.data(),expected.audio.value.data(),128,"all32 audio samples match bitwise");
    }
    expect(actual.intact()&&expected.intact(),"State/Work/audio redzones intact");
    expect(fpcr()==mode,"driver/reference inherit FPCR exactly");
}
void refreshAudio(Fixture& a,Fixture& b,unsigned block){
    std::uint32_t w=0xb7281945u+block*1747u;
    for(unsigned i=0;i<32;++i)a.audio.value[i]=b.audio.value[i]=random(w,.12f);
}
void ownersAndEvents(std::uint64_t mode){
    for(unsigned id=0;id<24;++id){Fixture a;prepare(a,0,id%2,100+id);Fixture b=a;
        const float v=id==23?2.f:(id==4||id==12||id==22?-4.25f:(id==11?1.75f:.78f));
        eventBoth(a,b,id,v);expect(fpcr()==mode,"event preserves FPCR");
        if(id>=5&&id<=12)expect(a.state.value.starOwner.publicStar[id-5].target==v,"Star IDs address only Mac public8");
        else expect(a.state.value.otherPublic[id<5?id:id-8].target==v,"non-Star IDs address compact PE16");
        compare(a,b,mode);
    }
    Fixture a;prepare(a,0,0,130);const auto before=a.state.value;
    for(unsigned bad:{24u,0xffffffffu})expect(!event(a,bad,.5f)&&same(a.state.value,before),"invalid ID rejects atomically");
    for(float bad:{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()})
        for(unsigned id:{0u,5u,12u,23u})expect(!event(a,id,bad)&&same(a.state.value,before),"nonfinite event rejects atomically");
    expect(!event(a,5,-.001f)&&same(a.state.value,before),"Mac physical guard retained without widening");
    auto& n=a.state.value.otherPublic[0];n.current=-std::numeric_limits<float>::max();const auto finiteBefore=a.state.value;
    expect(!event(a,0,std::numeric_limits<float>::max())&&same(a.state.value,finiteBefore),"finite PE subtraction overflow rejects before affected-node commit");
    prepare(a,0,0,131);Fixture b=a;
    eventBoth(a,b,3,.8f);compare(a,b,mode);const auto rem=a.state.value.otherPublic[3].remaining;
    eventBoth(a,b,3,.8f);expect(a.state.value.otherPublic[3].remaining==256,"dirty duplicate PE event deliberately restarts256");
    compare(a,b,mode);expect(a.state.value.otherPublic[3].remaining==rem,"one tick follows deliberate duplicate restart");
    const auto accepted=a.state.value;expect(!event(a,5,2)&&same(a.state.value,accepted),"later rejected event retains previous accepted pending events");
    prepare(a,0,0,132);b=a;
    const float old=a.state.value.otherPublic[0].target;
    eventBoth(a,b,0,.8f);eventBoth(a,b,0,old);
    expect(a.state.value.otherPublic[0].dirty!=0,"changed then restored real event remains dirty");compare(a,b,mode);
}
void mastersAndDedup(std::uint64_t mode){
    Fixture a;prepare(a,0,1,140);auto& s=a.state.value;
    s.starOwner.publicStar[1].current=s.starOwner.publicStar[1].target=.003f;
    s.starOwner.mono[1].current=s.starOwner.mono[1].target=.003f;
    s.starOwner.inner[5].current=s.starOwner.inner[5].target=.003f;s.starOwner.nativeCurrent[5]=.003f;
    Fixture b=a;const auto inactiveStar=s.starNeural;const auto inactiveGains=s.starOwner;
    eventBoth(a,b,3,.91f);eventBoth(a,b,6,0);eventBoth(a,b,13,.76f);
    for(unsigned tick=1;tick<=257;++tick){refreshAudio(a,b,1400+tick);compare(a,b,mode);
        if(tick<=96)expect(s.starOwner.mono[1].remaining==96-tick&&s.leadMaster.remaining==96-tick,"Star and Lead each consume one of96 block ticks");
        if(tick==96)expect(bits(s.starOwner.nativeCurrent[5])==0xb01e0000u&&s.starOwner.mono[1].dirty,"negative Master current overshoot is preserved through tick96");
        if(tick==97)expect(bits(s.starOwner.nativeCurrent[5])==0&&s.starOwner.mono[1].dirty==0&&s.leadMaster.dirty==0,"tick97 snaps both96-step owners exactly once");
        if(tick<=256)expect(s.otherPublic[3].remaining==256-tick&&s.otherPublic[3].dirty,"clean public master is its only256-step owner");
    }
    expect(s.otherPublic[3].dirty==0&&s.cleanControls.master==.91f,"clean tick257 emits exact target after256 FADDs");
    expect(same(s.starNeural.condition.currentScale,inactiveStar.condition.currentScale)&&same(s.starNeural.recurrent,inactiveStar.recurrent),"inactive Star recurrence/current conditioning is preserved through257 control ticks");
    expect(same(s.starOwner.outputGain,inactiveGains.outputGain)&&same(s.starOwner.polarityGain,inactiveGains.polarityGain),"inactive Star audio gains are never consumed");
    // Caller-only snapshot dedup, matching NativeSignalPath's before/after amp
    // comparison. No production Native code or polling assumption is changed.
    prepare(a,1,0,141);b=a;std::array<float,24> old{},next{};
    for(unsigned id=0;id<24;++id)old[id]=next[id]=(id>=5&&id<=12)?s.starOwner.publicStar[id-5].target:s.otherPublic[id<5?id:id-8].target;
    unsigned delivered=0;
    auto snapshot=[&](){for(unsigned id=0;id<24;++id)if(old[id]!=next[id]){eventBoth(a,b,id,next[id]);++delivered;}old=next;};
    next[3]=.88f;snapshot();compare(a,b,mode);const auto count=s.otherPublic[3].remaining;
    for(unsigned block=0;block<10;++block){snapshot();compare(a,b,mode);}
    expect(delivered==1&&s.otherPublic[3].remaining==count-10,"identical snapshots deliver zero setters and do not restart pending ramp");
    next[3]=.6f;snapshot();next[3]=.88f;snapshot();compare(a,b,mode);
    expect(delivered==3&&s.otherPublic[3].remaining==255,"changed/restored snapshots are two real events, then one tick");
}
void bodyAndInactive(std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path){
        Fixture a;prepare(a,selected,path,200+selected*2+path);Fixture b=a;
        const auto before=a.state.value;const auto opaque=before.starOwner;
        for(unsigned tick=0;tick<20;++tick){
            if(tick==2){eventBoth(a,b,0,.72f);eventBoth(a,b,5,.81f);eventBoth(a,b,17,.23f);eventBoth(a,b,14,.26f);}
            if(tick==4){eventBoth(a,b,4,-4.f);eventBoth(a,b,12,-6.f);eventBoth(a,b,22,-3.f);}
            refreshAudio(a,b,2000+selected*40+path*20+tick);compare(a,b,mode);
        }
        const auto& s=a.state.value;
        expect(same(s.clean.alignment,before.clean.alignment),"dormant clean embedded ring is never read, changed or validated");
        for(unsigned i=0;i<3;++i)expect(s.router.alignment[i].writeIndex==((before.router.alignment[i].writeIndex+20*32)&127),"all three outer rings advance exactly once each block");
        expect(s.lead.alignment.writeIndex==(selected==2?((before.lead.alignment.writeIndex+20*32)&127):before.lead.alignment.writeIndex),"Lead internal ring advances only in selected Lead body");
        if(selected!=0)expect(recurrenceSame(s.clean.neural,before.clean.neural)&&s.clean.outputGain.current==before.clean.outputGain.current
            &&same(s.clean.polarityGain,before.clean.polarityGain),"inactive clean recurrence/audio-gain current remains unchanged while target may schedule");
        if(selected!=1)expect(same(s.starNeural.recurrent,before.starNeural.recurrent)&&same(s.starNeural.condition.currentScale,before.starNeural.condition.currentScale),"inactive Star recurrence/current conditioning remains unchanged");
        if(selected!=2)expect(recurrenceSame(s.lead.front,before.lead.front)&&recurrenceSame(s.lead.back,before.lead.back)
            &&recurrenceSame(s.lead.alternateFront,before.lead.alternateFront)&&recurrenceSame(s.lead.alternateBack,before.lead.alternateBack),"all inactive Lead recurrence banks remain unchanged");
        expect(!same(s.clean.neural.features,before.clean.neural.features)&&!same(s.starNeural.features,before.starNeural.features)
            &&!same(s.lead.front.features,before.lead.front.features)&&!same(s.lead.back.features,before.lead.back.features)
            &&!same(s.lead.alternateFront.features,before.lead.alternateFront.features)&&!same(s.lead.alternateBack.features,before.lead.alternateBack.features),"all six conditioners update even while their audio bodies are inactive");
        expect(opaqueUnchanged(s.starOwner,opaque),"all25 Mac node metadata/reserves/steps remain byte-exact");
        expect(s.lead.currentPath==path&&s.lead.requestedPath==path,"public bright/shift do not invent a Lead path request");
    }
    Fixture a;prepare(a,2,0,220);auto& l=a.state.value.lead;
    auto poison=[](auto& n,unsigned used,unsigned hidden){for(unsigned i=used;i<288;++i){
        n.condition.targetScale[i]=n.condition.targetOffset[i]=n.condition.currentScale[i]=n.condition.currentOffset[i]=f32(0x7fc17e57);}
        for(unsigned i=hidden;i<48;++i)n.recurrent.hidden[i]=f32(0x7fc31a15);};
    poison(l.front,192,32);poison(l.back,96,16);const auto before=l;
    a.state.value.starOwner.publicStar[2].declaredDefault=f32(0x7fc12345);
    a.state.value.starOwner.inner[3].skew=std::numeric_limits<float>::infinity();
    Fixture b=a;compare(a,b,mode);
    expect(std::isfinite(l.front.condition.targetScale[0])&&std::isfinite(l.back.condition.targetOffset[95]),"used Lead targets stay finite alongside untouched poisoned tails");
    expect(std::memcmp(l.front.condition.currentScale.data()+192,before.front.condition.currentScale.data()+192,96*4)==0
        &&std::memcmp(l.back.recurrent.hidden.data()+16,before.back.recurrent.hidden.data()+16,32*4)==0,"unused Lead tails and hidden slots preserve arbitrary object bits");
}
void switches(std::uint64_t mode){
    for(unsigned from=0;from<3;++from)for(unsigned to=0;to<3;++to)if(from!=to){
        Fixture a;prepare(a,from,(from+to)%2,300+from*3+to);Fixture b=a;
        const auto initial=a.state.value;eventBoth(a,b,23,float(to));
        for(unsigned tick=1;tick<=76;++tick){refreshAudio(a,b,3000+tick);const auto before=a.state.value;
            compare(a,b,mode);
            if(tick<75)expect(a.state.value.router.currentModel==from,"old-current body remains selected during fade-out");
            if(tick==75){expect(a.state.value.router.currentModel==to&&a.state.value.router.pending==0,"completed fade commits selector only after block75 audio");
                if(to==1)expect(same(a.state.value.starNeural.recurrent,before.starNeural.recurrent),"new Star body does not run on handoff block");
            }
            if(tick==76){expect(a.state.value.router.currentModel==to,"new-current body begins next block");
                if(to==1)expect(!same(a.state.value.starNeural.recurrent,before.starNeural.recurrent),"Star recurrence begins only after handoff");}
        }
        expect(same(a.state.value.clean.alignment,initial.clean.alignment),"selection never resets dormant clean history");
        expect(opaqueUnchanged(a.state.value.starOwner,initial.starOwner),"selection never seeds/forces/clears Star owner opaque fields");
    }
    Fixture a;prepare(a,0,0,330);Fixture b=a;eventBoth(a,b,23,1);
    for(unsigned tick=1;tick<=151;++tick){compare(a,b,mode);
        if(tick==75)expect(a.state.value.router.modelFade[1].remainingSamples==2400,"OWN Fs48k/ms50 fixture schedules75 fade-in blocks at handoff");
        if(tick==150)expect(a.state.value.router.modelFade[1].remainingSamples==0,"OWN fixture finishes75 fade-in blocks");}
    expect(bits(a.state.value.router.modelFade[1].current)==0x3f800000u,"next block snaps completed fade exactly to target");
    prepare(a,0,1,331);b=a;
    for(unsigned to:{1u,2u,0u,2u,1u}){eventBoth(a,b,23,float(to));compare(a,b,mode);}
    expect(a.state.value.router.requestedModel==1,"repeated pending reversals retain most recent requested model");
    // Non-one-hot prepared fades retain raw inactive branch contribution.
    prepare(a,1,0,332);auto& r=a.state.value.router;
    r.modelFade={{{.25f,.25f,0},{.5f,.5f,0},{-.125f,-.125f,0}}};b=a;const auto before=a.state.value;
    compare(a,b,mode);
    expect(recurrenceSame(a.state.value.clean.neural,before.clean.neural)&&recurrenceSame(a.state.value.lead.front,before.lead.front),"nonzero inactive fades do not execute inactive bodies");
    Fixture solo;prepare(solo,1,0,332);solo.state.value.router.modelFade=r.modelFade;
    solo.state.value.router.modelFade[0]={0,0,0};solo.state.value.router.modelFade[2]={0,0,0};
    expect(process(solo)&&!same(a.audio.value,solo.audio.value),"delayed raw inactive branches contribute through their supplied nonzero fades");
}
void rejected(Fixture& f,const char* why){const auto before=f.state.value;const auto audio=f.audio.value;
    expect(!process(f),why);++rejections;
    expect(same(f.state.value,before)&&same(f.audio.value,audio)&&f.intact(),"rejection atomically preserves all caller State/audio/redzones");
}
void guardTests(std::uint64_t mode){
    Fixture f;prepare(f,1,0,400);const auto baseline=f.state.value;const auto audio=f.audio.value;
    auto rawReject=[&](float* pointer){countHeap=true;
        const bool ok=mac::processPreparedMixedAmpBlock32(pointer,modelData,f.state.value,f.work.value);countHeap=false;
        ++blocks;++rejections;expect(!ok&&same(f.state.value,baseline)&&same(f.audio.value,audio)&&f.intact(),"invalid/overlapping raw audio span rejects before any caller write");};
    rawReject(nullptr);
    alignas(float)std::array<unsigned char,132> bytes{};const auto bytesBefore=bytes;
    rawReject(reinterpret_cast<float*>(bytes.data()+1));expect(same(bytes,bytesBefore),"misaligned raw pointer is never dereferenced");
    rawReject(reinterpret_cast<float*>(UINTPTR_MAX-63u));
    rawReject(f.state.value.starNeural.condition.currentScale.data());
    rawReject(f.work.value.audio.data());
    {
        // Both references denote live objects; State is the actual Work member.
        f.work.value.staged=baseline;const auto before=f.work.value;
        countHeap=true;const bool ok=mac::processPreparedMixedAmpBlock32(f.audio.value.data(),modelData,f.work.value.staged,f.work.value);countHeap=false;++blocks;++rejections;
        expect(!ok&&same(f.work.value,before)&&same(f.audio.value,audio),"live Work.staged/Work overlap rejects before copying");
    }
    {
        StarModelData mutableModel=modelData;const auto modelBefore=mutableModel;
        countHeap=true;const bool ok=mac::processPreparedMixedAmpBlock32(mutableModel.network.input.data(),mutableModel,f.state.value,f.work.value);countHeap=false;++blocks;++rejections;
        expect(!ok&&same(mutableModel,modelBefore)&&same(f.state.value,baseline),"live writable audio array inside mutable model rejects without casting away const");
    }
    for(unsigned id:{0u,3u,14u,23u}){f.state.value=baseline;auto& n=f.state.value.otherPublic[id<5?id:id-8];n.mode^=4;rejected(f,"wrong PE node profile rejected");}
    f.state.value=baseline;f.state.value.leadMaster.steps=95;rejected(f,"wrong unique Lead96 profile rejected");
    for(unsigned field=0;field<5;++field){f.state.value=baseline;
        if(field==0)f.state.value.router.currentModel=3;
        if(field==1)f.state.value.router.alignment[2].writeIndex=128;
        if(field==2)f.state.value.lead.currentPath=2;
        if(field==3)f.state.value.lead.alignmentPath=2;
        if(field==4)f.state.value.router.pending=2;
        rejected(f,"invalid operational selector/index rejects before body");}
    f.state.value=baseline;f.state.value.router.fadeTiming[0]={std::numeric_limits<float>::max(),std::numeric_limits<float>::max()};rejected(f,"finite Mac scheduling overflow rejected");
    f.state.value=baseline;f.state.value.clean.outputTiming={std::numeric_limits<float>::max(),2.f};rejected(f,"finite PE ms*Fs scheduling overflow rejected in PE order");
    f.state.value=baseline;f.audio.value[1]=std::numeric_limits<float>::quiet_NaN();rejected(f,"nonfinite input audio rejected");f.audio.value=audio;
    f.state.value=baseline;f.state.value.starNeural.condition.currentScale[3]=std::numeric_limits<float>::infinity();rejected(f,"selected nonfinite neural current rejected");
    f.state.value=baseline;expect(event(f,0,.78f)&&event(f,4,std::numeric_limits<float>::max()),"finite PE output overflow event is staged without fabricated physical clamp");
    rejected(f,"late nonfinite PE output target rejects after staged delivery");
    expect(f.work.value.staged.otherPublic[0].dirty==0,"late PE rejection retains evidence that earlier public row really advanced in Work");
    f.state.value=baseline;expect(event(f,0,.78f),"prepare earlier PE work for Mac rejection witness");
    auto& n=f.state.value.starOwner.publicStar[0];n.current=n.increment=std::numeric_limits<float>::max();n.remaining=1;n.dirty=1;
    rejected(f,"late Mac Owner FADD rejection propagates and rolls back PE work");
    expect(f.work.value.staged.otherPublic[0].dirty==0,"Mac Owner rejection occurs after earlier PE delivery in Work");
    f.state.value=baseline;f.state.value.otherPublic[3].current=f.state.value.otherPublic[3].increment=std::numeric_limits<float>::max();f.state.value.otherPublic[3].remaining=1;f.state.value.otherPublic[3].dirty=1;
    rejected(f,"finite PE FADD overflow rejects emitted value");
    expect(fpcr()==mode,"all negative paths preserve FPCR");
}
void dualAndDiagnostics(std::uint64_t mode,double& worstMicroseconds){
    Fixture left,right;prepare(left,1,0,500);prepare(right,2,1,501);Fixture expectedLeft=left,expectedRight=right;
    for(unsigned b=0;b<8;++b){refreshAudio(left,expectedLeft,5000+b);refreshAudio(right,expectedRight,6000+b);
        compare(left,expectedLeft,mode);const auto untouched=left.state.value;compare(right,expectedRight,mode);
        expect(same(left.state.value,untouched),"right channel never mutates independent left State");}
    const auto rightBefore=right.state.value;const auto rightAudio=right.audio.value;
    left.state.value.starOwner.inner[0].mode=8;rejected(left,"one rejected mono channel does not commit");
    expect(same(right.state.value,rightBefore)&&same(right.audio.value,rightAudio),"one mono rejection leaves opposite channel untouched; no pair-atomic claim");
    // Bounded, diagnostic only. Timer calls are outside the counted DSP entry.
    for(unsigned model=0;model<3;++model)for(unsigned path=0;path<2;++path){Fixture f;prepare(f,model,path,550+model*2+path);
        for(unsigned b=0;b<8;++b){const auto begin=std::chrono::steady_clock::now();const bool ok=process(f);const auto end=std::chrono::steady_clock::now();
            expect(ok,"bounded diagnostic prepared block accepted");
            const double us=std::chrono::duration<double,std::micro>(end-begin).count();if(us>worstMicroseconds)worstMicroseconds=us;}}
}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t a){if(countHeap.load(std::memory_order_relaxed))++news;void* p=nullptr;if(posix_memalign(&p,static_cast<std::size_t>(a),n?n:1)!=0)throw std::bad_alloc();return p;}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;
    const auto starHash=hash(&modelData,sizeof(modelData)),cleanHash=hash(&pe::d30ModelData(),sizeof(pe::D30ModelData));
    const auto frontHash=hash(&pe::leadFrontModelData(),sizeof(pe::LeadFrontModelData)),backHash=hash(&pe::leadBackModelData(),sizeof(pe::LeadBackModelData));
    const auto altFrontHash=hash(&pe::leadAlternateFrontModelData(),sizeof(pe::LeadAlternateFrontModelData)),altBackHash=hash(&pe::leadAlternateBackModelData(),sizeof(pe::LeadAlternateBackModelData));
    double worst=0;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);expect(fpcr()==mode,"FPCR mode explicitly installed by OWN test");
        phase="owners/events";ownersAndEvents(mode);
        phase="Masters/dedup";mastersAndDedup(mode);
        phase="active/inactive bodies";bodyAndInactive(mode);
        phase="routing/switches";switches(mode);
        phase="guards/rollback";guardTests(mode);
        phase="dual/diagnostics";dualAndDiagnostics(mode,worst);
    }
    expect(news==0&&deletes==0,"zero new/delete in every counted event/process/reference path");
    expect(starHash==hash(&modelData,sizeof(modelData))&&cleanHash==hash(&pe::d30ModelData(),sizeof(pe::D30ModelData))
        &&frontHash==hash(&pe::leadFrontModelData(),sizeof(pe::LeadFrontModelData))&&backHash==hash(&pe::leadBackModelData(),sizeof(pe::LeadBackModelData))
        &&altFrontHash==hash(&pe::leadAlternateFrontModelData(),sizeof(pe::LeadAlternateFrontModelData))&&altBackHash==hash(&pe::leadAlternateBackModelData(),sizeof(pe::LeadAlternateBackModelData)),"all399128 shared model bytes remain immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"driver_entries\":%llu,\"reference_blocks\":%llu,\"events\":%llu,\"rejections\":%llu,\"new\":%llu,\"delete\":%llu,\"state_bytes\":%zu,\"work_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"diagnostic_max_block_us\":%.3f,\"timing_is_WCET\":false,\"scope\":\"OWN_prepared_mixed_composition\",\"original_calls\":0}\n",
        failures?"false":"true",checks,failures,blocks,references,events,rejections,news.load(),deletes.load(),sizeof(mac::PreparedMixedAmpState),sizeof(mac::PreparedMixedAmpWork),worst);
    return failures?1:0;
}
