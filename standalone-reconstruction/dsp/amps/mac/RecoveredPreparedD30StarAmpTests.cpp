#include "RecoveredPreparedD30StarAmp.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacMonoGain.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared D30/Star Mac driver tests require Apple ARM64.
#endif
namespace {
namespace pe=reloaded::dsp::amps;
namespace mac=pe::mac;
namespace pt=preparedMixedTest;
using pt::same;using pt::require;
using State=mac::PreparedD30StarAmpState;using Work=mac::PreparedD30StarAmpWork;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,blocks=0,references=0,events=0,rejections=0;
unsigned long long lateBodyRejections=0,lateControlRejections=0,aliasRejections=0,masterTicks=0;
std::array<unsigned long long,4> referenceBodies{};
const char* phase="startup";
struct Observe {Observe(){countHeap=true;}~Observe(){countHeap=false;}};
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
float f32(std::uint32_t v){float f;std::memcpy(&f,&v,4);return f;}
void expect(bool ok,const char* message){
    ++checks;if(!ok){++failures;if(failures<20)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}
}
template<class T>auto digest(const T& object){
    std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> out{};
    CC_SHA256(&object,sizeof(object),out.data());return out;
}
template<class Neural>bool currentRecurrenceSame(const Neural& a,const Neural& b){
    return same(a.recurrent,b.recurrent)&&same(a.condition.currentScale,b.condition.currentScale)
        &&same(a.condition.currentOffset,b.condition.currentOffset);
}
struct Fixture {
    pt::Guarded<State> state;pt::Guarded<Work> work;pt::Guarded<std::array<float,32>> audio;
    bool intact()const{return state.intact()&&work.intact()&&audio.intact();}
};
mac::StarParameter64& d30Node(mac::D30OwnerState& s,unsigned i){
    if(i<5)return s.publicD30[i];i-=5;if(i<5)return s.mono[i];i-=5;
    if(i<4)return s.inner[i];return s.audio[i-4];
}
template<class Node>void metadata(Node& n,unsigned i){
    n.declaredDefault=f32(0x7fc12345);n.minimum=f32(0x7f800000);
    n.maximum=f32(0xff800000);n.skew=f32(0x7fc54321);
    for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(31+i+j);
    for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(71+i+j);
    for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(113+i+j);
}
// Explicit OWN fixture policy, not the new driver's lifecycle or Source ctor.
// Existing bounded effects and forces are called separately before processing.
void prepare(Fixture& f,unsigned selected,unsigned path,unsigned seed,bool warm=true){
    auto& s=f.state.value;std::memset(&s,0,sizeof(s));
    for(unsigned i=0;i<16;++i)metadata(d30Node(s.d30Owner,i),i);
    for(unsigned i=0;i<25;++i)metadata(pt::node(s.starOwner,i),i+16);
    mac::seedD30OwnerOperationalDefaults(s.d30Owner);
    mac::seedStarOwnerOperationalDefaults(s.starOwner);
    constexpr float clean[]{.41f,.63f,.22f,.37f,-1.5f};
    constexpr float star[]{.53f,.34f,.39f,.61f,.27f,.66f,1.f,-3.f};
    for(unsigned i=0;i<5;++i)require(mac::setPublicNativePhysicalTarget(s.d30Owner,i,clean[i]));
    for(unsigned i=0;i<8;++i)require(mac::setPublicNativePhysicalTarget(s.starOwner,i+5,star[i]));
    require(mac::applyD30NeuralPrepareEffect(s.d30Owner.nativeCurrent.data(),mac::macD30ModelData(),s.d30Neural));
    require(mac::snapD30GainsFromExistingNodeTargets(s.d30Owner,48000));
    require(mac::applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),pt::modelData,s.starNeural));
    require(mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000));
    require(mac::forceOwnerPublic5(s.d30Owner)&&mac::forceOwnerPublic8(s.starOwner));
    require(mac::forceOwnerMono5(s.d30Owner)&&mac::forceOwnerInner4(s.d30Owner,mac::macD30ModelData(),s.d30Neural)
        &&mac::forceOwnerOutputPolarity2(s.d30Owner));
    require(mac::forceOwnerMono8(s.starOwner)&&mac::forceOwnerInner7(s.starOwner,pt::modelData,s.starNeural)
        &&mac::forceOwnerOutputPolarity2(s.starOwner));
    s.leadControls={.31f,.48f,1,0,.62f,.28f,.59f,.71f,.44f,.25f,1};
    pe::prepareLeadMono(48000,s.leadControls,-2,path,s.lead);
    const float lead[]{s.leadControls.master,s.leadControls.presence,s.leadControls.bright,
        s.leadControls.shift,s.leadControls.gain,s.leadControls.bass,s.leadControls.middle,
        s.leadControls.treble,s.leadControls.volume,-2,float(selected)};
    for(unsigned i=0;i<11;++i){auto& n=s.otherPublic[i];const unsigned id=i+13;
        n.target=n.current=lead[i];n.increment=(i+1)*.0002f;n.dirty=0;
        n.mode=id==23?1u:(id==15||id==16?2u:0u);n.steps=n.remaining=0;}
    s.leadMaster.target=s.leadMaster.current=s.leadControls.master;
    s.leadMaster.steps=96;s.leadMaster.dirty=0;s.leadMaster.increment=-.0123f;
    s.router.currentModel=s.router.requestedModel=selected;s.router.pending=0;
    std::uint32_t word=0x81a72b93u+7919u*seed;
    for(unsigned i=0;i<3;++i){auto& ring=s.router.alignment[i];
        ring.writeIndex=(seed*13+i*29)%128;ring.delaySamples=13+i*31;
        if(warm)pt::fill(ring.samples,word,.06f);
        s.router.fadeTiming[i]={48000,50};s.router.modelFade[i]={float(i==selected),float(i==selected),0};
    }
    s.lead.alignment.writeIndex=(seed*17+23)%128;s.lead.alignment.delaySamples=47;
    if(warm){
        pt::warmNormal(s.d30Neural,word);pt::warmNormal(s.starNeural,word);
        pt::warmNormal(s.lead.front,word);pt::warmNormal(s.lead.back,word);
        pt::warmAlternate(s.lead.alternateFront,word);pt::warmAlternate(s.lead.alternateBack,word);
        pt::fill(s.lead.alignment.samples,word,.05f);
        s.d30Owner.outputGain={.71f,.93f,448};s.d30Owner.polarityGain={.83f,1,512};
        s.starOwner.outputGain={.61f,.73f,384};s.starOwner.polarityGain={.84f,1,640};
        s.lead.outputGain[0]={.67f,.82f,352};s.lead.outputGain[1]={.56f,.79f,384};
        s.lead.polarityGain[0]={.75f,1,544};s.lead.polarityGain[1]={.82f,1,640};
        s.lead.shiftPolarity={.9f,1,352};
    }
    for(auto& x:f.audio.value)x=pt::random(word,.14f);
}
void clone(Fixture& destination,const Fixture& source){std::memcpy(&destination,&source,sizeof(source));}
bool process(Fixture& f){
    Observe observe;++blocks;
    return mac::processPreparedD30StarAmpBlock32(f.audio.value.data(),pt::modelData,f.state.value,f.work.value);
}
bool event(Fixture& f,unsigned id,float value){
    Observe observe;++events;
    return mac::setPreparedD30StarAmpTarget(f.state.value,static_cast<pe::AmpParameterId>(id),value);
}
void referenceEvent(State& s,unsigned id,float value){
    if(id<5)ownedStarReference::target(&s.d30Owner.publicD30[id],value);
    else if(id<13)ownedStarReference::target(&s.starOwner.publicStar[id-5],value);
    else pe::setAmpParameterTarget(s.otherPublic[id-13],value);
}
void eventBoth(Fixture& a,Fixture& b,unsigned id,float value){
    expect(event(a,id,value),"physical event accepted");
    {Observe observe;referenceEvent(b.state.value,id,value);}
    expect(same(a.state.value,b.state.value),"event affects exactly its unique public owner");
}
template<class Public,class Mono>void referencePublic(Public& publics,Mono& mono){
    for(unsigned i=0;i<publics.size();++i){float value;
        if(ownedStarReference::tick(&publics[i],value,true))ownedStarReference::target(&mono[i],value);}
}
void multiply(float* samples,float gain){for(unsigned i=0;i<32;++i)samples[i]=samples[i]*gain;}
// Manual routing/active-stage composition, not a call to the new driver/Router.
// Qualified mathematical leaves remain shared dependencies, not new originals.
bool reference(std::array<float,32>& audio,State& s){
    referencePublic(s.d30Owner.publicD30,s.d30Owner.mono);
    referencePublic(s.starOwner.publicStar,s.starOwner.mono);
    for(unsigned id=13;id<24;++id){float value;
        if(!pe::advanceAmpParameterBlock(s.otherPublic[id-13],value))continue;
        switch(id){
            case 13:pe::setAmpParameterTarget(s.leadMaster,value);break;
            case 14:s.leadControls.presence=value;break;case 15:s.leadControls.bright=value;break;
            case 16:s.leadControls.shift=value;break;case 17:s.leadControls.gain=value;break;
            case 18:s.leadControls.bass=value;break;case 19:s.leadControls.middle=value;break;
            case 20:s.leadControls.treble=value;break;case 21:s.leadControls.volume=value;break;
            case 22:pe::setLeadMonoOutputDecibels(value,s.lead);break;
            case 23:if(!mac::requestMacAmpModel(value,s.router))return false;break;
        }
    }
    if(!mac::advanceOwnerDownstream32(s.d30Owner,mac::macD30ModelData(),s.d30Neural)
        ||!mac::advanceOwnerDownstream32(s.starOwner,pt::modelData,s.starNeural))return false;
    float value;if(pe::advanceAmpParameterBlock(s.leadMaster,value))s.leadControls.master=value;
    pe::setLeadMonoControls(s.leadControls,s.lead);
    const std::array<bool,3> categories{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    pe::updateLeadFrontCondition(s.lead.frontControls,categories,s.lead.front);
    pe::updateLeadBackCondition(s.lead.backControls,s.lead.back);
    pe::updateLeadAlternateFrontCondition(s.lead.frontControls,categories,s.lead.alternateFront);
    pe::updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    std::array<std::array<float,32>,3> branch{{audio,audio,audio}};
    for(unsigned i=0;i<3;++i)reloaded::dsp::processRingDelayBlock32(branch[i].data(),s.router.alignment[i]);
    if(s.router.currentModel==0){auto* b=branch[0].data();auto& o=s.d30Owner;
        multiply(b,o.levels.inputLinear);
        if(!mac::updateD30Condition(o.nativeCurrent,mac::macD30ModelData(),s.d30Neural))return false;
        mac::processD30CoreBlock32(b,b,mac::macD30ModelData(),s.d30Neural);
        multiply(b,o.levels.compensationLinear);multiply(b,o.levels.outputLinear);
        mac::processMonoGainBlock32(b,o.outputGain);mac::processMonoGainBlock32(b,o.polarityGain);++referenceBodies[0];
    }else if(s.router.currentModel==1){auto* b=branch[1].data();auto& o=s.starOwner;
        multiply(b,f32(0x3eb5aa19));
        if(!mac::updateStarCondition(o.nativeCurrent,pt::modelData,s.starNeural))return false;
        mac::processStarCoreBlock32(b,b,pt::modelData,s.starNeural);
        multiply(b,o.compensationLinear);multiply(b,f32(0x3fb4ce08));
        mac::processMonoGainBlock32(b,o.outputGain);mac::processMonoGainBlock32(b,o.polarityGain);++referenceBodies[1];
    }else{++referenceBodies[2+s.lead.currentPath];pe::processLeadMonoBlock32(branch[2].data(),s.lead);}
    for(unsigned i=0;i<3;++i)mac::processMonoGainBlock32(branch[i].data(),s.router.modelFade[i]);
    for(unsigned i=0;i<32;++i){float sum=0;sum=sum+branch[0][i];sum=sum+branch[1][i];sum=sum+branch[2][i];audio[i]=sum;}
    auto& r=s.router;const auto& fade=r.modelFade[r.currentModel];
    if(r.currentModel!=r.requestedModel&&(std::fabs(fade.target-fade.current)<=0x1.4f8b58p-17f||fade.remainingSamples<=0)){
        r.currentModel=r.requestedModel;r.pending=0;
        if(mac::setMacGainLinearTarget(r.modelFade[r.currentModel],r.fadeTiming[r.currentModel],1)==mac::GainControlUpdate::rejected)return false;}
    ++references;return true;
}
void compare(Fixture& a,Fixture& b,std::uint64_t mode){
    bool ref;{Observe observe;ref=reference(b.audio.value,b.state.value);}
    const bool ok=process(a);expect(ref&&ok,"admitted explicit composition and driver accept");
    if(ref&&ok){expect(same(a.state.value,b.state.value),"every prepared State byte matches explicit public/body/router composition");
        expect(same(a.audio.value,b.audio.value),"all32 audio words match without gain/phase/lag/tolerance adjustment");}
    expect(a.intact()&&b.intact()&&fpcr()==mode,"driver/reference preserve canaries and FPCR");
}
void refresh(Fixture& a,Fixture& b,unsigned tick){
    std::uint32_t word=0xb7281945u+tick*1747u;
    for(unsigned i=0;i<32;++i)a.audio.value[i]=b.audio.value[i]=pt::random(word,.12f);
}
void owners(std::uint64_t mode){
    for(unsigned id=0;id<24;++id){Fixture a,b;prepare(a,id%3,id%2,100+id);clone(b,a);
        const float value=id==23?2.9f:(id==4||id==12||id==22?-4.25f:(id==11?1.75f:.78f));
        eventBoth(a,b,id,value);compare(a,b,mode);
    }
    Fixture a,b;prepare(a,0,0,130);clone(b,a);
    eventBoth(a,b,3,.91f);compare(a,b,mode);
    eventBoth(a,b,3,.91f);expect(a.state.value.d30Owner.publicD30[3].remaining==256,"dirty physical duplicate restarts the sole D30 Master256");
    compare(a,b,mode);expect(a.state.value.d30Owner.publicD30[3].remaining==255,"D30 Master consumes one tick after duplicate");
    const auto before=a.state.value;
    for(unsigned id=0;id<24;++id)for(float invalid:{f32(0x7fc12345),f32(0x7f800000),f32(0xff800000)}){
        expect(!event(a,id,invalid)&&same(a.state.value,before),"nonfinite physical event rejects entire State unchanged");++rejections;}
    for(unsigned bad:{24u,0xffffffffu}){expect(!event(a,bad,.5f)&&same(a.state.value,before),"invalid public ID rejects");++rejections;}
    expect(!event(a,5,-.01f)&&!event(a,11,2.01f)&&same(a.state.value,before),"Star physical mapper guard preserved");rejections+=2;
}
void masters(std::uint64_t mode){
    Fixture a,b;prepare(a,2,1,140);clone(b,a);const auto d30Before=a.state.value.d30Neural;
    const auto starBefore=a.state.value.starNeural;const auto d30Gains=a.state.value.d30Owner;
    const auto starGains=a.state.value.starOwner;
    eventBoth(a,b,3,.91f);eventBoth(a,b,6,.87f);eventBoth(a,b,13,.76f);
    for(unsigned tick=1;tick<=257;++tick){refresh(a,b,1000+tick);compare(a,b,mode);++masterTicks;const auto& s=a.state.value;
        if(tick<=96)expect(s.starOwner.mono[1].remaining==96-tick&&s.leadMaster.remaining==96-tick,"two independent internal Master96 owners advance once");
        if(tick==96)expect(s.starOwner.mono[1].dirty&&s.leadMaster.dirty,"last96th additions retain dirty");
        if(tick==97)expect(!s.starOwner.mono[1].dirty&&!s.leadMaster.dirty
            &&s.starOwner.nativeCurrent[5]==.87f&&s.leadControls.master==.76f,"next tick emits both exact96-step targets");
        if(tick<=256)expect(s.d30Owner.publicD30[3].remaining==256-tick&&s.d30Owner.publicD30[3].dirty,"D30 publicMaster256 advances exactly once per driver block");
    }
    const auto& s=a.state.value;
    expect(!s.d30Owner.publicD30[3].dirty&&s.d30Owner.nativeCurrent[2]==.91f,"D30 tick257 delivers exact target through Mono/inner");
    expect(currentRecurrenceSame(s.d30Neural,d30Before)&&currentRecurrenceSame(s.starNeural,starBefore),"inactive Mac recurrence and conditioncurrents remain bitwise unchanged");
    expect(same(s.d30Owner.outputGain,d30Gains.outputGain)&&same(s.d30Owner.polarityGain,d30Gains.polarityGain)
        &&same(s.starOwner.outputGain,starGains.outputGain)&&same(s.starOwner.polarityGain,starGains.polarityGain),"inactive Mac audio gains are not rendered");
}
void steady(std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path)for(unsigned warm=0;warm<2;++warm){
        Fixture a,b;prepare(a,selected,path,200+selected*4+path*2+warm,warm);clone(b,a);const auto before=a.state.value;
        for(unsigned tick=0;tick<12;++tick){
            if(tick==2){eventBoth(a,b,0,.72f);eventBoth(a,b,5,.81f);eventBoth(a,b,17,.23f);eventBoth(a,b,14,.26f);}
            if(tick==4){eventBoth(a,b,4,-4);eventBoth(a,b,12,-6);eventBoth(a,b,22,-3);}
            if(tick==6){eventBoth(a,b,11,1.75f);eventBoth(a,b,15,.75f);eventBoth(a,b,16,.25f);}
            refresh(a,b,2000+selected*100+path*40+warm*20+tick);compare(a,b,mode);
        }
        const auto& s=a.state.value;
        for(unsigned i=0;i<3;++i)expect(s.router.alignment[i].writeIndex==((before.router.alignment[i].writeIndex+12*32)&127),"three outer rings advance once per block");
        expect(s.lead.alignment.writeIndex==(selected==2?((before.lead.alignment.writeIndex+12*32)&127):before.lead.alignment.writeIndex),"only selected Lead consumes its declared internal alignment");
        if(selected!=0)expect(pt::recurrenceSame(s.d30Neural,before.d30Neural)&&s.d30Owner.outputGain.current==before.d30Owner.outputGain.current,"inactive D30 retains recurrence and audio-gain current");
        if(selected!=1)expect(currentRecurrenceSame(s.starNeural,before.starNeural)&&s.starOwner.outputGain.current==before.starOwner.outputGain.current,"inactive Star retains recurrence and audio-gain current");
        if(selected!=2)expect(pt::recurrenceSame(s.lead.front,before.lead.front)&&pt::recurrenceSame(s.lead.back,before.lead.back)
            &&pt::recurrenceSame(s.lead.alternateFront,before.lead.alternateFront)&&pt::recurrenceSame(s.lead.alternateBack,before.lead.alternateBack),"inactive Lead retains all four recurrent banks");
        expect(!same(s.d30Neural.features,before.d30Neural.features)&&!same(s.starNeural.features,before.starNeural.features)
            &&!same(s.lead.front.features,before.lead.front.features)&&!same(s.lead.alternateBack.features,before.lead.alternateBack.features),"all model conditioners respond even inactive");
        expect(pt::opaqueUnchanged(s.starOwner,before.starOwner)&&s.lead.currentPath==path&&s.lead.requestedPath==path,"opaque Star nodes preserved; Bright/Shift do not invent LeadPath requests");
        for(unsigned i=0;i<16;++i){const auto& n=d30Node(const_cast<mac::D30OwnerState&>(s.d30Owner),i);const auto& old=d30Node(const_cast<mac::D30OwnerState&>(before.d30Owner),i);
            expect(std::memcmp(&n,&old,0x28)==0&&n.reserved2d==old.reserved2d&&n.steps==old.steps,"D30 node metadata/opaque bytes and steps preserved");}
    }
}
void switches(std::uint64_t mode){
    for(unsigned from=0;from<3;++from)for(unsigned to=0;to<3;++to)if(from!=to){
        Fixture a,b;prepare(a,from,(from+to)%2,300+from*3+to);clone(b,a);eventBoth(a,b,23,float(to));
        for(unsigned tick=1;tick<=76;++tick){refresh(a,b,3000+tick);const auto before=a.state.value;
            compare(a,b,mode);const auto& s=a.state.value;
            expect(s.router.currentModel==(tick<75?from:to),"old body remains until fade75 tail, next body begins next block");
            if(tick==75){if(to==0)expect(same(s.d30Neural.recurrent,before.d30Neural.recurrent),"new D30 recurrence untouched on handoff block");
                if(to==1)expect(same(s.starNeural.recurrent,before.starNeural.recurrent),"new Star recurrence untouched on handoff block");}
            if(tick==76){if(to==0)expect(!same(s.d30Neural.recurrent,before.d30Neural.recurrent),"new D30 starts on block after handoff");
                if(to==1)expect(!same(s.starNeural.recurrent,before.starNeural.recurrent),"new Star starts on block after handoff");}
        }
    }
    Fixture a,b;prepare(a,0,1,330);clone(b,a);eventBoth(a,b,23,1.9f);
    for(unsigned tick=0;tick<160;++tick){
        if(tick==9)eventBoth(a,b,23,2.9f);
        if(tick==21)eventBoth(a,b,23,-.1f);
        if(tick==40)eventBoth(a,b,23,1.1f);
        refresh(a,b,4000+tick);compare(a,b,mode);
    }
}
void rejectProcess(Fixture& f,std::uint64_t mode,const char* message){
    const auto before=f.state.value;const auto audio=f.audio.value;
    expect(!process(f)&&same(f.state.value,before)&&same(f.audio.value,audio),message);
    expect(f.intact()&&fpcr()==mode,"rejection preserves redzones and FPCR");++rejections;
}
void guards(std::uint64_t mode){
    for(unsigned kind=0;kind<2;++kind)for(unsigned i=0;i<(kind?25u:16u);++i)for(unsigned field=0;field<5;++field){
        Fixture a;prepare(a,0,0,500);
        auto& n=kind?pt::node(a.state.value.starOwner,i):d30Node(a.state.value.d30Owner,i);
        if(field==0)n.mode^=7;else if(field==1)n.steps^=1;
        else if(field==2)n.target=f32(0x7fc12345);else if(field==3)n.current=f32(0x7f800000);else n.increment=f32(0xff800000);
        rejectProcess(a,mode,"invalid Mac prepared-node profile rejects complete State/audio");
    }
    for(unsigned i=0;i<11;++i)for(unsigned field=0;field<3;++field){Fixture a;prepare(a,0,0,501);auto& n=a.state.value.otherPublic[i];
        if(field==0)n.mode^=7;else if(field==1)n.steps=1;else n.current=f32(0x7fc12345);
        rejectProcess(a,mode,"invalid compact Lead/selector node rejects");}
    for(unsigned field=0;field<12;++field){Fixture a;prepare(a,0,0,502);auto& s=a.state.value;
        switch(field){
            case 0:s.d30Owner.outputTiming.sampleRate=44100;break;
            case 1:s.starOwner.outputTiming.sampleRate=96000;break;
            case 2:s.lead.outputTiming.sampleRate=32000;break;
            case 3:s.router.fadeTiming[2].sampleRate=192000;break;
            case 4:s.d30Owner.nativeCurrent[2]=f32(0x7fc12345);break;
            case 5:s.starOwner.compensationLinear=f32(0x7f800000);break;
            case 6:s.router.currentModel=3;break;case 7:s.router.pending=2;break;
            case 8:s.lead.currentPath=2;break;case 9:s.leadMaster.steps=0;break;
            case 10:s.router.alignment[1].writeIndex=128;break;
            case 11:s.d30Neural.recurrent.hidden[3]=f32(0x7fc12345);break;
        }rejectProcess(a,mode,"invalid internal48k/owner/router/selected neural field rejects");
    }
    for(unsigned i=0;i<32;++i){Fixture a;prepare(a,0,0,503);a.audio.value[i]=f32(0x7fc12345);rejectProcess(a,mode,"each nonfinite input lane rejects unchanged");}
    {
        Fixture a;prepare(a,0,0,504);
        require(event(a,0,.81f)&&event(a,5,.74f)&&event(a,22,std::numeric_limits<float>::max()));
        rejectProcess(a,mode,"late Lead output derived overflow rolls back earlier D30/Star public/condition stages");++lateControlRejections;
        const auto& candidate=a.work.value.staged;
        float mappedStarGain;require(mac::starGainTargetFromPhysical(.74f,mappedStarGain));
        expect(candidate.d30Owner.nativeCurrent[0]==.81f&&candidate.starOwner.nativeCurrent[0]==mappedStarGain
            &&!std::isfinite(candidate.lead.outputGain[0].target),"late control witness: candidate reached both Mac downstreams and overflowed Lead output; caller state was not committed");
    }
    {
        Fixture a;prepare(a,0,0,505);auto& o=a.state.value.d30Owner;
        o.levels.compensationLinear=o.levels.outputLinear=std::numeric_limits<float>::max();
        const auto before=a.state.value;
        rejectProcess(a,mode,"late D30 active arithmetic failure rolls back rings/control/neural/audio gain and caller audio");++lateBodyRejections;
        bool nonfinite=false;for(float x:a.work.value.audio)nonfinite|=!std::isfinite(x);
        expect(a.work.value.staged.router.alignment[0].writeIndex==((before.router.alignment[0].writeIndex+32)&127)
            &&!same(a.work.value.staged.d30Neural.recurrent,before.d30Neural.recurrent)&&nonfinite,"late D30 witness: ring and selected recurrence actually advanced before output rejection");
    }
    {
        Fixture a;prepare(a,1,0,506);a.state.value.starOwner.compensationLinear=std::numeric_limits<float>::max();
        a.state.value.starOwner.outputGain.current=a.state.value.starOwner.outputGain.target=std::numeric_limits<float>::max();
        a.state.value.starOwner.outputGain.remainingSamples=0;
        const auto before=a.state.value;
        rejectProcess(a,mode,"late Star active arithmetic failure rolls back complete transaction");++lateBodyRejections;
        bool nonfinite=false;for(float x:a.work.value.audio)nonfinite|=!std::isfinite(x);
        expect(a.work.value.staged.router.alignment[1].writeIndex==((before.router.alignment[1].writeIndex+32)&127)
            &&!same(a.work.value.staged.starNeural.recurrent,before.starNeural.recurrent)&&nonfinite,"late Star witness: ring and selected recurrence actually advanced before output rejection");
    }
}
void aliases(std::uint64_t mode){
    Fixture f;prepare(f,0,0,600);const auto before=f.state.value;const auto audioBefore=f.audio.value;bool accepted;
    {Observe observe;++blocks;accepted=mac::processPreparedD30StarAmpBlock32(nullptr,pt::modelData,f.state.value,f.work.value);}
    expect(!accepted&&same(f.state.value,before)&&same(f.audio.value,audioBefore),"null audio rejects before access");++rejections;
    for(unsigned which=0;which<2;++which){
        float* audio=which?f.work.value.audio.data():f.state.value.router.alignment[0].samples.data();
        const auto work=f.work.value;
        {Observe observe;++blocks;accepted=mac::processPreparedD30StarAmpBlock32(audio,pt::modelData,f.state.value,f.work.value);}
        expect(!accepted&&same(f.state.value,before)&&same(f.work.value,work),"live audio subobject overlapping State/Work rejects before stores");++rejections;++aliasRejections;
    }
    {
        std::memcpy(&f.work.value.staged,&f.state.value,sizeof(State));const auto work=f.work.value;
        {Observe observe;++blocks;accepted=mac::processPreparedD30StarAmpBlock32(f.audio.value.data(),pt::modelData,f.work.value.staged,f.work.value);}
        expect(!accepted&&same(f.work.value,work)&&same(f.audio.value,audioBefore),"live State member inside Work rejects before stores");++rejections;++aliasRejections;
    }
    {
        auto model=pt::modelData;const auto old=model;
        {Observe observe;++blocks;accepted=mac::processPreparedD30StarAmpBlock32(model.hyperBias.data(),model,f.state.value,f.work.value);}
        expect(!accepted&&same(model,old)&&same(f.state.value,before),"live mutable model audio subobject overlap rejects without model writes");++rejections;++aliasRejections;
    }
    expect(f.intact()&&fpcr()==mode,"alias guards preserve canaries and FPCR");
}
void unreadTails(std::uint64_t mode){
    Fixture a,b;prepare(a,2,0,700);auto& l=a.state.value.lead;
    for(unsigned i=192;i<288;++i)l.front.condition.currentScale[i]=l.front.condition.targetScale[i]=f32(0x7fc12345);
    for(unsigned i=96;i<288;++i)l.back.condition.currentOffset[i]=l.back.condition.targetOffset[i]=f32(0x7fc54321);
    for(unsigned i=32;i<48;++i)l.front.recurrent.hidden[i]=f32(0x7fc32145);
    for(unsigned i=16;i<48;++i)l.back.recurrent.hidden[i]=f32(0x7fc32541);
    const auto before=l;clone(b,a);compare(a,b,mode);
    expect(std::memcmp(l.front.condition.currentScale.data()+192,before.front.condition.currentScale.data()+192,96*4)==0
        &&std::memcmp(l.back.recurrent.hidden.data()+16,before.back.recurrent.hidden.data()+16,32*4)==0,"unused Lead tails preserve arbitrary initialized bits");
}
} // namespace
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){
    RestoreFp restore;const auto d30Hash=digest(mac::macD30ModelData()),starHash=digest(pt::modelData);
    const auto frontHash=digest(pe::leadFrontModelData()),backHash=digest(pe::leadBackModelData());
    const auto altFrontHash=digest(pe::leadAlternateFrontModelData()),altBackHash=digest(pe::leadAlternateBackModelData());
    for(std::uint64_t mode:{0ull,0x1000000ull}){
        fpcr(mode);phase="unique public owners";owners(mode);phase="three Masters";masters(mode);
        phase="steady selected/inactive";steady(mode);phase="switch/pending selector";switches(mode);
        phase="atomic guards/late failure";guards(mode);phase="legal subobject overlaps";aliases(mode);
        phase="unread Lead tails";unreadTails(mode);
    }
    phase="final";expect(d30Hash==digest(mac::macD30ModelData())&&starHash==digest(pt::modelData)
        &&frontHash==digest(pe::leadFrontModelData())&&backHash==digest(pe::leadBackModelData())
        &&altFrontHash==digest(pe::leadAlternateFrontModelData())&&altBackHash==digest(pe::leadAlternateBackModelData()),"all six model SHA256 values unchanged");
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during driver/reference/event entries");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"driver_entries\":%llu,\"reference_comparison_blocks\":%llu,\"event_entries\":%llu,\"rejection_entries\":%llu,\"late_body_rejection_cases\":%llu,\"late_control_rejection_cases\":%llu,\"legal_subobject_alias_rejections\":%llu,\"master_comparison_ticks\":%llu,\"reference_bodies\":[%llu,%llu,%llu,%llu],\"new\":%llu,\"delete\":%llu,\"state_bytes\":%zu,\"work_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"qualification\":\"owned_prepared_d30mac_starmac_leadpe_not_lifecycle_stereo_or_native\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,blocks,references,events,rejections,lateBodyRejections,lateControlRejections,aliasRejections,masterTicks,
        referenceBodies[0],referenceBodies[1],referenceBodies[2],referenceBodies[3],news.load(),deletes.load(),sizeof(State),sizeof(Work));
    return failures?1:0;
}
