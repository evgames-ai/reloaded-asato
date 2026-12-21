#include "RecoveredPreparedMixedAmpLifecycle.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <atomic>
#include <chrono>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN mixed lifecycle tests require Apple ARM64.
#endif
namespace {
using namespace preparedMixedTest;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,freshCalls=0,warmCalls=0,batchCalls=0,rejections=0,referenceCalls=0,blocks=0;
const char* phase="start";
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
struct RestoreFp{std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
std::uint32_t bits(float f){std::uint32_t x;std::memcpy(&x,&f,4);return x;}
float f32(std::uint32_t x){float f;std::memcpy(&f,&x,4);return f;}
void expect(bool b,const char* m){++checks;if(!b){++failures;if(failures<24)std::fprintf(stderr,"FAIL [%s] %s\n",phase,m);}}
void bytes(const void* actual,const void* expected,std::size_t n,const char* m){
    const bool equal=std::memcmp(actual,expected,n)==0;expect(equal,m);
    if(!equal&&failures<24){auto* a=static_cast<const unsigned char*>(actual);auto* b=static_cast<const unsigned char*>(expected);
        for(std::size_t i=0;i<n;++i)if(a[i]!=b[i]){std::fprintf(stderr," first differing byte %zu: %02x != %02x\n",i,a[i],b[i]);break;}}
}
void slice(const mac::PreparedMixedAmpState& s,mac::PreparedMixedAmpPeSlice& p){
    std::memcpy(&p.clean,&s.clean,sizeof(p.clean));std::memcpy(&p.lead,&s.lead,sizeof(p.lead));
    std::memcpy(&p.otherPublic,&s.otherPublic,sizeof(p.otherPublic));std::memcpy(&p.leadMaster,&s.leadMaster,sizeof(p.leadMaster));
    std::memcpy(&p.cleanControls,&s.cleanControls,sizeof(p.cleanControls));std::memcpy(&p.leadControls,&s.leadControls,sizeof(p.leadControls));
}
void physical(const mac::PreparedMixedAmpState& s,mac::PreparedMixedAmpPhysical24& values){
    for(unsigned id=0;id<24;++id)values[id]=(id>=5&&id<=12)?s.starOwner.publicStar[id-5].target:s.otherPublic[id<5?id:id-8].target;
}
void workAudioMarker(Fixture& f){for(unsigned i=0;i<32;++i)f.work.value.audio[i]=f32(0x7fc90000u+i);}
bool apply(Fixture& f,const mac::PreparedMixedAmpPeSlice* pe=nullptr,const mac::PreparedMixedAmpPhysical24* values=nullptr,
           const StarModelData& model=modelData){countHeap=true;bool ok;
    if(pe){++freshCalls;require(values!=nullptr);ok=mac::applyFreshPreparedMixedAmpLifecycle(*pe,*values,model,f.state.value,f.work.value);}
    else if(values){++batchCalls;ok=mac::applyWarmPreparedMixedAmpLifecycle(*values,model,f.state.value,f.work.value);}
    else {++warmCalls;ok=mac::applyWarmPreparedMixedAmpLifecycle(model,f.state.value,f.work.value);}
    countHeap=false;return ok;
}
void refCopyPe(const mac::PreparedMixedAmpPeSlice& p,mac::PreparedMixedAmpState& s){
    s.clean=p.clean;s.lead=p.lead;s.otherPublic=p.otherPublic;s.leadMaster=p.leadMaster;s.cleanControls=p.cleanControls;s.leadControls=p.leadControls;
}
bool refEvent(mac::PreparedMixedAmpState& s,unsigned id,float v){
    if(id>=5&&id<=12)return mac::setPublicNativePhysicalTarget(s.starOwner,id,v);
    pe::setAmpParameterTarget(s.otherPublic[id<5?id:id-8],v);return true;
}
bool refDeliver(mac::PreparedMixedAmpState& s,unsigned id,float v){
    switch(id){
        case 0:s.cleanControls.volume=v;break;case 1:s.cleanControls.bass=v;break;case 2:s.cleanControls.cut=v;break;case 3:s.cleanControls.master=v;break;
        case 4:pe::setD30MonoOutputDecibels(v,s.clean);break;case 13:pe::setAmpParameterTarget(s.leadMaster,v);break;
        case 14:s.leadControls.presence=v;break;case 15:s.leadControls.bright=v;break;case 16:s.leadControls.shift=v;break;case 17:s.leadControls.gain=v;break;
        case 18:s.leadControls.bass=v;break;case 19:s.leadControls.middle=v;break;case 20:s.leadControls.treble=v;break;case 21:s.leadControls.volume=v;break;
        case 22:pe::setLeadMonoOutputDecibels(v,s.lead);break;case 23:return mac::requestMacAmpModel(v,s.router);
        default:return false;
    }return true;
}
void conditionPe(mac::PreparedMixedAmpState& s){
    pe::setD30MonoControls(s.cleanControls,s.clean);pe::setLeadMonoControls(s.leadControls,s.lead);
    pe::updateD30Condition(s.clean.controls,pe::d30ModelData(),s.clean.neural);
    const std::array<bool,3> c{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    pe::updateLeadFrontCondition(s.lead.frontControls,c,s.lead.front);pe::updateLeadBackCondition(s.lead.backControls,s.lead.back);
    pe::updateLeadAlternateFrontCondition(s.lead.frontControls,c,s.lead.alternateFront);pe::updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
}
// Independent explicit recipe over previously qualified effects/forces. The
// NEW lifecycle helper is never invoked to produce its own expected state.
bool reference(mac::PreparedMixedAmpState& s,const mac::PreparedMixedAmpPeSlice* pe,
               const mac::PreparedMixedAmpPhysical24* values){
    if(pe){refCopyPe(*pe,s);std::memset(&s.starNeural,0,sizeof(s.starNeural));
        mac::seedStarOwnerOperationalDefaults(s.starOwner);mac::seedMacAmpRoutingOperationalFields(s.router);}
    if(values)for(unsigned id=0;id<24;++id)if(!refEvent(s,id,(*values)[id]))return false;
    if(!mac::applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),modelData,s.starNeural)
       ||!mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000)
       ||!mac::snapMacAmpRoutingForPrepare(s.router,48000))return false;
    for(unsigned id=0;id<24;++id){
        if(id==5){if(!mac::forceOwnerPublic8(s.starOwner))return false;id=12;continue;}
        float v;if(!pe::resetAmpParameterToTarget(s.otherPublic[id<5?id:id-8],v)||!refDeliver(s,id,v))return false;
    }
    if(!mac::forceOwnerMono8(s.starOwner)||!mac::forceOwnerInner7(s.starOwner,modelData,s.starNeural)
       ||!mac::forceOwnerOutputPolarity2(s.starOwner))return false;
    float v;if(!pe::resetAmpParameterToTarget(s.leadMaster,v))return false;s.leadControls.master=v;
    conditionPe(s);++referenceCalls;return true;
}
void compare(Fixture& f,const mac::PreparedMixedAmpPeSlice* pe,const mac::PreparedMixedAmpPhysical24* values,std::uint64_t mode){
    auto expected=f.state.value;const auto workAudio=f.work.value.audio;
    countHeap=true;const bool ref=reference(expected,pe,values);countHeap=false;
    const bool ok=apply(f,pe,values);expect(ref&&ok,"finite explicit recipe and implementation accept");
    if(ref&&ok)bytes(&f.state.value,&expected,sizeof(expected),"all33352 bytes match explicit recipe without audio advancement");
    expect(same(f.work.value.audio,workAudio),"all128 Work.audio bytes remain untouched, including NaN markers");
    expect(f.intact(),"State/Work/audio canaries remain intact");expect(fpcr()==mode,"lifecycle preserves caller FPCR");
}
template<class Values>bool zero(const Values& a){for(float v:a)if(bits(v)!=0u)return false;return true;}
void freshTests(std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path){
        Fixture f,source;prepare(f,2,1,800+selected*2+path);prepare(source,selected,path,900+selected*2+path);workAudioMarker(f);
        mac::PreparedMixedAmpPeSlice pe;mac::PreparedMixedAmpPhysical24 v;slice(source.state.value,pe);physical(source.state.value,v);
        v[5]=.73f;v[6]=.3f;v[11]=float(path);v[12]=selected?-3.f:0.f;v[23]=float(selected);
        const auto inputPe=pe;const auto inputState=f.state.value;const auto inputValues=v;const auto oldMeta=f.state.value.starOwner;
        compare(f,&pe,&v,mode);const auto& s=f.state.value;
        expect(same(pe,inputPe)&&same(v,inputValues),"fresh PE slice and physical24 const inputs unchanged");
        expect(opaqueUnchanged(s.starOwner,oldMeta),"fresh operational seed preserves caller Owner metadata/opaque");
        expect(zero(s.starNeural.recurrent.scratch),"fresh neural/scratch positivezero is explicit OWN storage policy");
        expect(zero(s.starNeural.recurrent.hidden)&&zero(s.starNeural.condition.currentScale)&&zero(s.starNeural.condition.currentOffset),"neural prepare resets only Star hidden/current conditioning");
        expect(same(s.clean.neural.recurrent,inputPe.clean.neural.recurrent)&&same(s.lead.front.recurrent,inputPe.lead.front.recurrent)
            &&recurrenceSame(s.lead.alternateBack,inputPe.lead.alternateBack),"fresh consumes supplied PE recurrence, not old caller PE or zero models");
        expect(!same(s.clean.neural.recurrent,inputState.clean.neural.recurrent),"distinct source PE slice is actually consumed");
        expect(same(s.lead.alignment,inputPe.lead.alignment)&&same(s.clean.alignment,inputPe.clean.alignment),"supplied PE internal/dormant rings preserved exactly");
        for(unsigned i=0;i<3;++i)expect(s.router.alignment[i].writeIndex==0&&s.router.alignment[i].delaySamples==0&&zero(s.router.alignment[i].samples),"fresh Router seed+barrier supplieszero indices/delays and clears histories");
        expect(s.router.currentModel==0&&s.router.requestedModel==selected&&s.router.pending==unsigned(selected!=0),"fresh barrier existingrequested0 precedes explicit selector event");
        expect(bits(s.starOwner.inner[5].increment)==0xbe4cccccu,"defaultMaster.3 force retains obsolete inner increment from.5");
        expect(bits(s.starOwner.audio[0].increment)==bits(v[12])&&bits(s.starOwner.audio[1].increment)==0x80000000u,"fresh actual output setter computes its increment (zero becomes+0) while polarity-0 survives");
    }
    Fixture f,source;prepare(f,1,0,940);prepare(source,0,0,941);mac::PreparedMixedAmpPeSlice pe;slice(source.state.value,pe);
    mac::PreparedMixedAmpPhysical24 v;physical(source.state.value,v);
    v[12]=f32(0x35700000);compare(f,&pe,&v,mode);
    expect(bits(f.state.value.starOwner.publicStar[7].target)==0x35700000u,"supplied localfactory35700000 is stored explicitly, never guessed or replaced withzero");
}
void warmTests(std::uint64_t mode){
    for(unsigned which=0;which<10;++which){Fixture f;prepare(f,which%3,which%2,1000+which);workAudioMarker(f);
        auto& s=f.state.value;
        s.starOwner.publicStar[0].target=.81f;s.starOwner.publicStar[0].dirty=0;
        s.otherPublic[0].target=.74f;s.otherPublic[0].dirty=0;s.otherPublic[3].increment=-.019f;
        s.leadMaster.increment=-.007f;s.leadMaster.remaining=31;s.leadMaster.dirty=0;
        s.router.alignment[0].delaySamples=0xffffffffu;s.router.pending=which%2;
        s.starOwner.publicStar[2].declaredDefault=f32(0x7fc10203);s.starOwner.inner[4].skew=std::numeric_limits<float>::infinity();
        const auto before=s;mac::PreparedMixedAmpPhysical24 v;physical(s,v);
        if(which&1){v[0]=.23f;v[6]=.73f;v[12]=6.f;v[13]=.67f;v[23]=float((which+1)%3);}
        const auto valuesBefore=v;compare(f,nullptr,(which&1)?&v:nullptr,mode);
        expect(same(v,valuesBefore),"warm batch values never mutate");
        expect(opaqueUnchanged(s.starOwner,before.starOwner),"warm never seeds metadata/opaque/steps");
        expect(same(s.starNeural.recurrent.scratch,before.starNeural.recurrent.scratch),"warm Star scratch128 preserved bitwise");
        expect(same(s.clean.neural.recurrent,before.clean.neural.recurrent)&&same(s.lead.front.recurrent,before.lead.front.recurrent)
            &&same(s.lead.back.recurrent,before.lead.back.recurrent)&&recurrenceSame(s.lead.alternateFront,before.lead.alternateFront)
            &&recurrenceSame(s.lead.alternateBack,before.lead.alternateBack),"warm PE recurrence/current-conditioning is never reset or processed");
        expect(same(s.lead.alignment,before.lead.alignment)&&same(s.clean.alignment,before.clean.alignment),"warm PE internal/dormant rings untouched");
        expect(bits(s.otherPublic[3].increment)==((which&1)?bits((v[3]-before.otherPublic[3].current)/256.f):bits(before.otherPublic[3].increment)),"PE public force preserves increment; only an actual batch setter recomputes it");
        for(unsigned i=0;i<3;++i)expect(s.router.alignment[i].writeIndex==before.router.alignment[i].writeIndex
            &&s.router.alignment[i].delaySamples==before.router.alignment[i].delaySamples&&zero(s.router.alignment[i].samples),"warm clears Router histories but preserves indices/delays");
        if(!(which&1))for(unsigned id=0;id<24;++id){const float now=(id>=5&&id<=12)?s.starOwner.publicStar[id-5].target:s.otherPublic[id<5?id:id-8].target;
            const float old=(id>=5&&id<=12)?before.starOwner.publicStar[id-5].target:before.otherPublic[id<5?id:id-8].target;
            expect(bits(now)==bits(old),"warm keep-targets never applies factory/default values");}
        expect(s.starOwner.nativeCurrent[0]!=before.starOwner.nativeCurrent[0]&&s.cleanControls.volume!=before.cleanControls.volume,"dirty0 public forces really deliver both Mac and PE controls");
        expect(zero(s.starNeural.recurrent.hidden)&&zero(s.starNeural.condition.currentScale),"warm numericalprepare intentionally resets Star hidden/current, not PE");
        expect(s.leadMaster.remaining==0&&s.leadMaster.dirty==0&&s.leadControls.master==s.otherPublic[5].target,"one Lead96 force emits exact public13target without ticking96");
    }
}
void orderWitnesses(std::uint64_t mode){
    Fixture f;prepare(f,0,0,1100);workAudioMarker(f);auto& s=f.state.value;
    s.starOwner.audio[0].target=0;s.starOwner.outputGain={0,0,123};
    s.starOwner.publicStar[7].target=6;s.starOwner.publicStar[7].dirty=0;
    s.router.currentModel=s.router.requestedModel=0;s.router.pending=0;
    for(auto& g:s.router.modelFade)g={0,0,0};
    s.otherPublic[15].target=1;s.otherPublic[15].dirty=0;
    const auto before=s;compare(f,nullptr,nullptr,mode);
    float expectedLinear;expect(mac::macLinearGainFromDecibels(6,expectedLinear),"qualified linear helper accepts+6dB witness");
    expect(s.starOwner.outputGain.current==1&&bits(s.starOwner.outputGain.target)==bits(expectedLinear)
        &&s.starOwner.outputGain.remainingSamples==960,"old audio0dB snap precedes new+6dB force/scheduler");
    expect(s.router.currentModel==0&&s.router.requestedModel==1&&s.router.pending==1
        &&s.router.modelFade[0].current==1&&s.router.modelFade[0].target==0&&s.router.modelFade[0].remainingSamples==2400,"oldrequested0 barrier precedes publicselector1 even dirty0");
    auto wrong=s;expect(mac::snapStarGainsFromExistingNodeTargets(wrong.starOwner,48000)
        &&wrong.starOwner.outputGain.current!=s.starOwner.outputGain.current&&wrong.starOwner.outputGain.remainingSamples==0,"wrong late gain snap demonstrably removes correct output ramp");
    auto reverse=before.router;expect(mac::requestMacAmpModel(1,reverse)&&mac::snapMacAmpRoutingForPrepare(reverse,48000)
        &&reverse.currentModel==1&&reverse.modelFade[1].current==1,"wrong request-before-barrier has different selector/fade state");
    // Late rejection makes the otherwise overwritten first-conditioner result
    // visible in Work. It proves oldraw7 was used, without an observer hook.
    prepare(f,1,0,1101);workAudioMarker(f);s.starOwner.nativeCurrent={{.91f,.17f,.82f,.23f,.71f,.43f,1.2f}};
    s.starOwner.audio[0].target=std::numeric_limits<float>::max();s.starOwner.publicStar[7].target=6;
    const auto input=s;auto expectedNeural=s.starNeural;const auto wa=f.work.value.audio;
    expect(mac::applyStarNeuralPrepareEffect(input.starOwner.nativeCurrent.data(),modelData,expectedNeural),"oldraw7 prefix reference accepts");
    expect(!apply(f)&&same(s,input)&&same(f.work.value.audio,wa),"old internal output overflow rejects after neuralprefix; State/audio rollback");++rejections;
    expect(same(f.work.value.staged.starNeural,expectedNeural),"rejected Work prefix contains conditioner on OLD explicitraw7, before public/inner force");
    expect(same(f.work.value.staged.starOwner.nativeCurrent,input.starOwner.nativeCurrent),"no forced newraw7 is substituted before neural prepare");
}
// Explicit prepared-body reference; after lifecycle all public nodes are clean.
// No new lifecycle helper or new prepared process helper produces expected audio.
void multiply(float* a,float g){for(unsigned i=0;i<32;++i)a[i]=g*a[i];}
bool firstBlockReference(std::array<float,32>& a,mac::PreparedMixedAmpState& s){
    conditionPe(s);if(!mac::advanceOwner32(s.starOwner,modelData,s.starNeural))return false;
    std::array<std::array<float,32>,3> branch{{a,a,a}};
    for(unsigned i=0;i<3;++i)reloaded::dsp::processRingDelayBlock32(branch[i].data(),s.router.alignment[i]);
    const auto selected=s.router.currentModel;
    if(selected==0){auto& c=s.clean;auto* b=branch[0].data();multiply(b,pe::pow10ForAudio(-.75f));
        pe::updateD30Condition(c.controls,pe::d30ModelData(),c.neural);pe::processD30NeuralBlock32(b,b,c.neural);
        multiply(b,c.compensationGain);multiply(b,pe::pow10ForAudio(.05f));reloaded::dsp::processGainBlock32(b,c.outputGain);reloaded::dsp::processGainBlock32(b,c.polarityGain);
    }else if(selected==1){auto& o=s.starOwner;if(!mac::processStarActiveBlock32(branch[1].data(),branch[1].data(),o.nativeCurrent,o.compensationLinear,modelData,s.starNeural,o.outputGain,o.polarityGain))return false;
    }else pe::processLeadMonoBlock32(branch[2].data(),s.lead);
    for(unsigned i=0;i<3;++i)mac::processMonoGainBlock32(branch[i].data(),s.router.modelFade[i]);
    for(unsigned i=0;i<32;++i){float sum=0.f;sum=sum+branch[0][i];sum=sum+branch[1][i];sum=sum+branch[2][i];a[i]=sum;}
    const auto& fade=s.router.modelFade[selected];
    if(selected!=s.router.requestedModel&&(std::fabs(fade.target-fade.current)<=0x1.4f8b58p-17f||fade.remainingSamples<=0)){
        s.router.currentModel=s.router.requestedModel;s.router.pending=0;
        if(mac::setMacGainLinearTarget(s.router.modelFade[s.router.currentModel],s.router.fadeTiming[s.router.currentModel],1)==mac::GainControlUpdate::rejected)return false;}
    return true;
}
void firstBlocks(std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path){Fixture f;prepare(f,selected,path,1200+selected*2+path);workAudioMarker(f);
        if(selected==1)for(unsigned i=0;i<128;++i)f.state.value.starNeural.recurrent.scratch[i]=f32(i&1?0x7fc12345:0x80000000);
        const auto scratch=f.state.value.starNeural.recurrent.scratch;expect(apply(f),"prepared warm composition accepts all models/paths");
        expect(same(f.state.value.starNeural.recurrent.scratch,scratch),"readiness does not classify unread old scratch overwritten by body");
        auto expected=f.state.value;auto expectedAudio=f.audio.value;
        for(unsigned block=0;block<4;++block){countHeap=true;
            const bool ref=firstBlockReference(expectedAudio,expected);
            const bool ok=mac::processPreparedMixedAmpBlock32(f.audio.value.data(),modelData,f.state.value,f.work.value);countHeap=false;++blocks;
            expect(ref&&ok,"first prepared body block and explicit own reference accept");
            if(ref&&ok){bytes(&f.state.value,&expected,sizeof(expected),"first/subsequent prepared State matches explicit controls/body/router");bytes(f.audio.value.data(),expectedAudio.data(),128,"first/subsequent prepared audio matches bitwise");}
            expect(f.intact()&&fpcr()==mode,"prepared block canaries/FPCR");
        }
    }
}
void reject(Fixture& f,const char* message,const mac::PreparedMixedAmpPeSlice* pe=nullptr,const mac::PreparedMixedAmpPhysical24* values=nullptr,
            const StarModelData& model=modelData){const auto state=f.state.value;const auto audio=f.audio.value;const auto wa=f.work.value.audio;
    expect(!apply(f,pe,values,model),message);++rejections;
    expect(same(f.state.value,state)&&same(f.audio.value,audio)&&same(f.work.value.audio,wa)&&f.intact(),"rejection preserves all caller State/inputs/audio/canaries; Work.audio untouched");
}
void guardTests(std::uint64_t mode){Fixture f;prepare(f,1,0,1300);workAudioMarker(f);const auto baseline=f.state.value;
    mac::PreparedMixedAmpPhysical24 values;physical(baseline,values);
    for(unsigned id:{0u,5u,12u,23u}){f.state.value=baseline;auto bad=values;bad[id]=std::numeric_limits<float>::quiet_NaN();const auto saved=bad;reject(f,"nonfinite physical batch rejects atomically",nullptr,&bad);expect(same(bad,saved),"rejected batch unchanged");}
    f.state.value=baseline;auto bad=values;bad[5]=1.1f;reject(f,"retained Mac physical gain guard rejects without clamping",nullptr,&bad);
    f.state.value=baseline;f.state.value.clean.outputTiming.sampleRate=44100;reject(f,"preserved PE44100 rate rejected, never silently converted");
    f.state.value=baseline;f.state.value.lead.fadeTiming.sampleRate=96000;reject(f,"all preserved PE timings must be48k");
    f.state.value=baseline;f.state.value.starOwner.outputTiming.smoothingMilliseconds=std::numeric_limits<float>::infinity();reject(f,"preserved invalid Star ms eventually rejects rather than strengthening oldsnap helper");
    f.state.value=baseline;f.state.value.router.pending=255;reject(f,"Router narrow snap preserves invalid pending, selector force rejects");
    f.state.value=baseline;f.state.value.router.alignment[0].writeIndex=128;reject(f,"Router narrow snap preserves invalid cursor, request/readiness rejects");
    f.state.value=baseline;f.state.value.router.fadeTiming[0].smoothingMilliseconds=std::numeric_limits<float>::infinity();reject(f,"Router preserved bad ms rejected outside narrow helper");
    f.state.value=baseline;f.state.value.lead.back.recurrent.hidden[0]=std::numeric_limits<float>::infinity();reject(f,"late final readiness rejects retained PE hidden read by a body");
    expect(f.work.value.staged.starOwner.publicStar[0].dirty==0&&f.work.value.staged.otherPublic[0].dirty==0,"late readiness rejection occurs after both Mac and PE forces in Work");
    f.state.value=baseline;f.state.value.lead.alternateFront.recurrent.scale[3]=std::numeric_limits<float>::quiet_NaN();reject(f,"alternate current scale is read, never treated as overwritten scratch");
    f.state.value=baseline;bad=values;bad[22]=std::numeric_limits<float>::max();reject(f,"PE void Output overflow rejects after earlier forces",nullptr,&bad);
    expect(f.work.value.staged.otherPublic[0].dirty==0,"earlier dirty0 PE force ran before late Output rejection");
    f.state.value=baseline;f.state.value.otherPublic[3].mode=8;reject(f,"PE force profile guard rejects, not silently repaired");
    f.state.value=baseline;f.state.value.starOwner.mono[2].mode=8;reject(f,"Mac force false is propagated");
    f.state.value=baseline;f.state.value.starOwner.nativeCurrent[0]=std::numeric_limits<float>::quiet_NaN();reject(f,"existingraw7 finite guard rejects before force can replace it");
    f.state.value=baseline;pe::StarModelData badModel=modelData;badModel.network.outputBias=-0.f;const auto modelBefore=badModel;
    reject(f,"prepared model bias+0 guard rejects OWN invalid-identity control",nullptr,nullptr,badModel);expect(same(badModel,modelBefore),"invalid model control is never mutated");
    f.state.value=baseline;const auto stateBefore=f.state.value;const auto wa=f.work.value.audio;
    countHeap=true;const bool alias=mac::applyWarmPreparedMixedAmpLifecycle(f.state.value.lead.alternateFront.recurrent.hidden,modelData,f.state.value,f.work.value);countHeap=false;++batchCalls;++rejections;
    expect(!alias&&same(f.state.value,stateBefore)&&same(f.work.value.audio,wa),"live physical24 subobject inside writable State rejects before copying");
    f.work.value.staged=baseline;const auto workBefore=f.work.value;
    countHeap=true;const bool overlap=mac::applyWarmPreparedMixedAmpLifecycle(modelData,f.work.value.staged,f.work.value);countHeap=false;++warmCalls;++rejections;
    expect(!overlap&&same(f.work.value,workBefore),"live Work.staged/Work reference overlap rejects without invalid typed references");
    // Fresh failure must retain caller metadata/PE, never commit a partial seed.
    Fixture source;prepare(source,0,1,1301);mac::PreparedMixedAmpPeSlice pe;slice(source.state.value,pe);const auto peBefore=pe;
    f.state.value=baseline;bad=values;bad[12]=std::numeric_limits<float>::max();reject(f,"fresh late output derived failure discards seed/slice/batch",&pe,&bad);
    expect(same(pe,peBefore),"fresh rejected PE slice remains byte-exact");
    // No blind scan of dormant/unused tails or metadata.
    f.state.value=baseline;
    for(unsigned i=192;i<288;++i)f.state.value.lead.front.condition.currentScale[i]=f32(0x7fc10789);
    for(unsigned i=96;i<288;++i)f.state.value.lead.back.condition.currentOffset[i]=f32(0x7fc20678);
    for(unsigned i=32;i<48;++i)f.state.value.lead.front.recurrent.hidden[i]=f32(0x7fc30567);
    f.state.value.starOwner.publicStar[3].minimum=std::numeric_limits<float>::infinity();
    compare(f,nullptr,nullptr,mode);
}
void dualAndDiagnostics(std::uint64_t mode,double& maxUs){Fixture left,right;prepare(left,1,0,1400);prepare(right,2,1,1401);workAudioMarker(left);workAudioMarker(right);
    const auto rightBefore=right.state.value;expect(apply(left)&&same(right.state.value,rightBefore),"left composition cannot mutate independent right State");
    const auto leftBefore=left.state.value;right.state.value.lead.back.recurrent.hidden[0]=std::numeric_limits<float>::infinity();reject(right,"one mono rejection does not commit");
    expect(same(left.state.value,leftBefore),"opposite accepted State stays unchanged; no pairatomic claim");
    for(unsigned i=0;i<12;++i){Fixture f;prepare(f,i%3,i%2,1500+i);workAudioMarker(f);const auto t=std::chrono::steady_clock::now();const bool ok=apply(f);const auto end=std::chrono::steady_clock::now();
        expect(ok&&fpcr()==mode,"bounded owned lifecycle diagnostic accepts");const double us=std::chrono::duration<double,std::micro>(end-t).count();if(us>maxUs)maxUs=us;}
}
std::array<std::uint64_t,6> modelHashes(){return {{hash(&modelData,sizeof(modelData)),
    hash(&pe::d30ModelData(),sizeof(pe::D30ModelData)),hash(&pe::leadFrontModelData(),sizeof(pe::LeadFrontModelData)),
    hash(&pe::leadBackModelData(),sizeof(pe::LeadBackModelData)),hash(&pe::leadAlternateFrontModelData(),sizeof(pe::LeadAlternateFrontModelData)),
    hash(&pe::leadAlternateBackModelData(),sizeof(pe::LeadAlternateBackModelData))}};}
} // namespace
void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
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
int main(){RestoreFp restore;const auto modelBefore=modelHashes();double maxUs=0;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){fpcr(mode);expect(fpcr()==mode,"test installs FPCR0/FZ1 explicitly");
        phase="fresh";freshTests(mode);phase="warm";warmTests(mode);phase="order";orderWitnesses(mode);
        phase="first blocks";firstBlocks(mode);phase="guards";guardTests(mode);phase="dual/timing";dualAndDiagnostics(mode,maxUs);}
    expect(news==0&&deletes==0,"zero new/delete across counted lifecycle/reference/process/guard entries");
    expect(modelHashes()==modelBefore,"all399128 shared Star/PE model bytes remain immutable");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"fresh_entries\":%llu,\"warm_entries\":%llu,\"batch_entries\":%llu,\"reference_recipes\":%llu,\"prepared_blocks\":%llu,\"rejections\":%llu,\"new\":%llu,\"delete\":%llu,\"state_bytes\":%zu,\"work_bytes\":%zu,\"PE_slice_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"diagnostic_max_lifecycle_us\":%.3f,\"is_WCET\":false,\"new_original_calls\":0,\"scope\":\"OWN_mixed_lifecycle_composition_only\"}\n",
        failures?"false":"true",checks,failures,freshCalls,warmCalls,batchCalls,referenceCalls,blocks,rejections,news.load(),deletes.load(),sizeof(mac::PreparedMixedAmpState),sizeof(mac::PreparedMixedAmpWork),sizeof(mac::PreparedMixedAmpPeSlice),maxUs);
    return failures?1:0;
}
