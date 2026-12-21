#include "RecoveredPreparedD30StarAmpLifecycle.hpp"
#include "PreparedMixedAmpTestSupport.hpp"
#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <atomic>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Prepared D30/Star lifecycle qualification requires Apple ARM64.
#endif
namespace {
namespace pe=reloaded::dsp::amps;namespace mac=pe::mac;namespace pt=preparedMixedTest;
using State=mac::PreparedD30StarAmpState;using Work=mac::PreparedD30StarAmpWork;
using Slice=mac::PreparedD30StarAmpLeadSlice;using Values=mac::PreparedD30StarAmpPhysical24;
using pt::same;using pt::require;
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,entries=0,referencePairs=0,freshPairs=0,warmPairs=0;
unsigned long long wrongOrderWitnesses=0,rejections=0,activePairs=0,domainWitnesses=0;
const char* phase="startup";
struct Observe {Observe(){countHeap=true;}~Observe(){countHeap=false;}};
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
float f32(std::uint32_t word){float v;std::memcpy(&v,&word,4);return v;}
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<20)std::fprintf(stderr,"FAIL [%s] %s\n",phase,message);}}
template<class T>auto digest(const T& object){std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> d{};CC_SHA256(&object,sizeof(object),d.data());return d;}
struct Fixture {pt::Guarded<State> state;pt::Guarded<Work> work;bool intact()const{return state.intact()&&work.intact();}};
enum class Kind {fresh,keep,batch};
mac::StarParameter64& d30Node(mac::D30OwnerState& s,unsigned i){
    if(i<5)return s.publicD30[i];i-=5;if(i<5)return s.mono[i];i-=5;
    if(i<4)return s.inner[i];return s.audio[i-4];
}
template<class Node>void metadata(Node& n,unsigned i){
    n.declaredDefault=f32(0x7fc12345);n.minimum=f32(0x7f800000);n.maximum=f32(0xff800000);n.skew=f32(0x7fc54321);
    for(unsigned j=0;j<n.reserved14.size();++j)n.reserved14[j]=std::byte(i+j+11);
    for(unsigned j=0;j<n.ownerBytes.size();++j)n.ownerBytes[j]=std::byte(i+j+67);
    for(unsigned j=0;j<n.reserved2d.size();++j)n.reserved2d[j]=std::byte(i+j+131);
}
void audioPoison(Fixture& f){
    constexpr std::uint32_t words[]{0x7fc12345,0x7f800000,0xff800000,0x80000000,0,1,0x807fffff,0x3f800000};
    for(unsigned i=0;i<32;++i)std::memcpy(&f.work.value.audio[i],&words[i%8],4);
}
void freshStorage(Fixture& f,unsigned seed){
    std::memset(&f.state.value,0xa5,sizeof(State));
    for(unsigned i=0;i<16;++i){auto& n=d30Node(f.state.value.d30Owner,i);metadata(n,i+seed);n.target=n.current=n.increment=f32(0x7fc21735);}
    for(unsigned i=0;i<25;++i){auto& n=pt::node(f.state.value.starOwner,i);metadata(n,i+seed+16);n.target=n.current=n.increment=f32(0x7fc13579);}
    for(auto& ring:f.state.value.router.alignment)for(auto& x:ring.samples)x=f32(0x7fc12345);
    audioPoison(f);
}
Values values(unsigned selected,unsigned seed){
    const float variation=float(seed%3)*.03f;
    return {{.41f+variation,.63f,.22f,.37f,-1.5f+float(seed%3),
        .53f,.34f,.39f,.61f,.27f,.66f,float(seed%3),-3.f,
        .31f,.48f,1.f,0.f,.62f,.28f,.59f,.71f,.44f,-2.f,float(selected)}};
}
void makeSlice(Slice& p,unsigned path,unsigned seed){
    std::memset(&p,0,sizeof(p));p.leadControls={.31f,.48f,1,0,.62f,.28f,.59f,.71f,.44f,.25f,1};
    pe::prepareLeadMono(48000,p.leadControls,-2,path,p.lead);
    const auto v=values(0,0);
    for(unsigned i=0;i<11;++i){auto& n=p.otherPublic[i];const unsigned id=i+13;
        n.mode=id==23?1u:(id==15||id==16?2u:0u);n.target=n.current=v[id];n.increment=(i+1)*-.003f;n.dirty=0;}
    p.leadMaster.current=p.leadMaster.target=p.leadControls.master;p.leadMaster.steps=96;p.leadMaster.dirty=0;p.leadMaster.increment=.0123f;
    std::uint32_t word=0x53721987u+seed*7919u;
    pt::warmNormal(p.lead.front,word);pt::warmNormal(p.lead.back,word);
    pt::warmAlternate(p.lead.alternateFront,word);pt::warmAlternate(p.lead.alternateBack,word);
    pt::fill(p.lead.alignment.samples,word,.04f);p.lead.alignment.writeIndex=(seed*17+23)%128;p.lead.alignment.delaySamples=47;
    // Unused normal-network tails have initialized nonfinite representations.
    for(unsigned i=192;i<288;++i)p.lead.front.condition.currentScale[i]=p.lead.front.condition.targetScale[i]=f32(0x7fc21537);
    for(unsigned i=96;i<288;++i)p.lead.back.condition.currentOffset[i]=p.lead.back.condition.targetOffset[i]=f32(0x7fc35719);
    for(unsigned i=32;i<48;++i)p.lead.front.recurrent.hidden[i]=f32(0x7fc31759);
    for(unsigned i=16;i<48;++i)p.lead.back.recurrent.hidden[i]=f32(0x7fc57913);
}
void refEvents(State& s,const Values& v){
    for(unsigned id=0;id<24;++id){
        if(id<5)ownedStarReference::target(&s.d30Owner.publicD30[id],v[id]);
        else if(id<13)ownedStarReference::target(&s.starOwner.publicStar[id-5],v[id]);
        else pe::setAmpParameterTarget(s.otherPublic[id-13],v[id]);
    }
}
template<class Public,class Mono>void refPublic(Public& p,Mono& mono){
    for(unsigned i=0;i<p.size();++i){float v;require(ownedStarReference::tick(&p[i],v,true,1));ownedStarReference::target(&mono[i],v);}
}
bool refForcePublic(State& s){
    refPublic(s.d30Owner.publicD30,s.d30Owner.mono);refPublic(s.starOwner.publicStar,s.starOwner.mono);
    for(unsigned id=13;id<24;++id){float v;if(!pe::resetAmpParameterToTarget(s.otherPublic[id-13],v))return false;
        switch(id){
            case 13:pe::setAmpParameterTarget(s.leadMaster,v);break;
            case 14:s.leadControls.presence=v;break;case 15:s.leadControls.bright=v;break;
            case 16:s.leadControls.shift=v;break;case 17:s.leadControls.gain=v;break;
            case 18:s.leadControls.bass=v;break;case 19:s.leadControls.middle=v;break;
            case 20:s.leadControls.treble=v;break;case 21:s.leadControls.volume=v;break;
            case 22:pe::setLeadMonoOutputDecibels(v,s.lead);break;
            case 23:if(!mac::requestMacAmpModel(v,s.router))return false;break;
        }
    }return true;
}
bool refFinishLead(State& s){
    float v;if(!pe::resetAmpParameterToTarget(s.leadMaster,v))return false;s.leadControls.master=v;
    pe::setLeadMonoControls(s.leadControls,s.lead);
    const std::array<bool,3> c{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    pe::updateLeadFrontCondition(s.lead.frontControls,c,s.lead.front);pe::updateLeadBackCondition(s.lead.backControls,s.lead.back);
    pe::updateLeadAlternateFrontCondition(s.lead.frontControls,c,s.lead.alternateFront);pe::updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    return true;
}
// Explicit OWN orchestration with independent A64 public event/force routing.
// Prepared effects/downstream math are shared qualified leaves, not new oracles.
// wrong1/2 deliberately move gain/Router snaps for concrete ordering witnesses.
bool reference(State& s,const Slice* slice,const Values* v,const pe::StarModelData& model=pt::modelData,unsigned wrong=0){
    if(slice){
        std::memcpy(&s.lead,&slice->lead,sizeof(s.lead));std::memcpy(&s.otherPublic,&slice->otherPublic,sizeof(s.otherPublic));
        std::memcpy(&s.leadMaster,&slice->leadMaster,sizeof(s.leadMaster));std::memcpy(&s.leadControls,&slice->leadControls,sizeof(s.leadControls));
        std::memset(&s.d30Neural,0,sizeof(s.d30Neural));std::memset(&s.starNeural,0,sizeof(s.starNeural));
        mac::seedD30OwnerOperationalDefaults(s.d30Owner);mac::seedStarOwnerOperationalDefaults(s.starOwner);mac::seedMacAmpRoutingOperationalFields(s.router);
    }
    if(v)refEvents(s,*v);
    if(!mac::applyD30NeuralPrepareEffect(s.d30Owner.nativeCurrent.data(),mac::macD30ModelData(),s.d30Neural))return false;
    if(wrong!=1&&!mac::snapD30GainsFromExistingNodeTargets(s.d30Owner,48000))return false;
    if(!mac::applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),model,s.starNeural))return false;
    if(wrong!=1&&!mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000))return false;
    if(wrong!=2&&!mac::snapMacAmpRoutingForPrepare(s.router,48000))return false;
    if(!refForcePublic(s))return false;
    if(wrong==2&&!mac::snapMacAmpRoutingForPrepare(s.router,48000))return false;
    if(!mac::forceOwnerMono5(s.d30Owner)||!mac::forceOwnerInner4(s.d30Owner,mac::macD30ModelData(),s.d30Neural)
        ||!mac::forceOwnerOutputPolarity2(s.d30Owner)||!mac::forceOwnerMono8(s.starOwner)
        ||!mac::forceOwnerInner7(s.starOwner,model,s.starNeural)||!mac::forceOwnerOutputPolarity2(s.starOwner)||!refFinishLead(s))return false;
    if(wrong==1&&(!mac::snapD30GainsFromExistingNodeTargets(s.d30Owner,48000)||!mac::snapStarGainsFromExistingNodeTargets(s.starOwner,48000)))return false;
    return true;
}
void makeWarm(Fixture& f,Slice& p,unsigned selected,unsigned path,unsigned seed){
    freshStorage(f,seed);makeSlice(p,path,seed);const auto v=values(selected,seed);require(reference(f.state.value,&p,&v));
    std::uint32_t word=0x3719a5e7u+seed*7919u;auto& s=f.state.value;
    pt::warmNormal(s.d30Neural,word);pt::warmNormal(s.starNeural,word);
    // Overwritten neural fields need not be finite. Scratch remains byte data.
    s.d30Neural.recurrent.hidden[3]=f32(0x7fc12345);s.starNeural.condition.currentOffset[12]=f32(0x7fc54321);
    constexpr std::uint32_t poison[]{0x7fc12345,0x7f800000,0xff800000,0x80000000,0,1,0x807fffff,0x3e800000};
    for(unsigned i=0;i<128;++i){std::memcpy(&s.d30Neural.recurrent.scratch[i],&poison[i%8],4);std::memcpy(&s.starNeural.recurrent.scratch[i],&poison[(i+3)%8],4);}
    s.router.currentModel=(selected+1)%3;s.router.requestedModel=selected;s.router.pending=seed%2;
    for(unsigned i=0;i<3;++i){auto& ring=s.router.alignment[i];ring.writeIndex=(seed*13+i*29)%128;ring.delaySamples=13+i*31;
        for(auto& x:ring.samples)x=f32(0x7fc19137);s.router.modelFade[i]={float(i==s.router.currentModel),float(i==s.router.currentModel),64};}
    audioPoison(f);
}
bool apply(Fixture& f,Kind kind,const Slice& p,const Values& v,const pe::StarModelData& model=pt::modelData){
    Observe observe;++entries;
    if(kind==Kind::fresh)return mac::applyFreshPreparedD30StarAmpLifecycle(p,v,model,f.state.value,f.work.value);
    if(kind==Kind::keep)return mac::applyWarmPreparedD30StarAmpLifecycle(model,f.state.value,f.work.value);
    return mac::applyWarmPreparedD30StarAmpLifecycle(v,model,f.state.value,f.work.value);
}
template<class Array>bool positiveZero(const Array& a){for(const auto& x:a){std::uint32_t bits;std::memcpy(&bits,&x,4);if(bits)return false;}return true;}
bool d30Opaque(const mac::D30OwnerState& a,const mac::D30OwnerState& b){
    for(unsigned i=0;i<16;++i){const auto& x=d30Node(const_cast<mac::D30OwnerState&>(a),i);const auto& y=d30Node(const_cast<mac::D30OwnerState&>(b),i);
        if(std::memcmp(reinterpret_cast<const unsigned char*>(&x)+4,reinterpret_cast<const unsigned char*>(&y)+4,0x24)||x.reserved2d!=y.reserved2d)return false;}
    return true;
}
bool starOpaque(const mac::StarOwnerState& a,const mac::StarOwnerState& b){
    for(unsigned i=0;i<25;++i){const auto& x=pt::node(const_cast<mac::StarOwnerState&>(a),i);const auto& y=pt::node(const_cast<mac::StarOwnerState&>(b),i);
        if(std::memcmp(reinterpret_cast<const unsigned char*>(&x)+4,reinterpret_cast<const unsigned char*>(&y)+4,0x24)||x.reserved2d!=y.reserved2d)return false;}
    return true;
}
void compare(Fixture& actual,Fixture& expected,Kind kind,const Slice& p,const Values& v,std::uint64_t mode){
    const auto before=actual.state.value;const auto workAudio=actual.work.value.audio;
    const auto oldSlice=p;const auto oldValues=v;bool ref;
    {Observe observe;ref=reference(expected.state.value,kind==Kind::fresh?&p:nullptr,kind==Kind::keep?nullptr:&v);}
    const bool ok=apply(actual,kind,p,v);expect(ref&&ok,"admitted explicit reference and lifecycle accept");
    if(ref&&ok){++referencePairs;if(kind==Kind::fresh)++freshPairs;else ++warmPairs;
        expect(same(actual.state.value,expected.state.value),"all33712 State bytes match explicit leaf composition");}
    expect(same(actual.work.value.audio,workAudio)&&same(p,oldSlice)&&same(v,oldValues),"Work.audio and readonly slice/physical24 are untouched");
    const auto& s=actual.state.value;const auto& leadBefore=kind==Kind::fresh?p.lead:before.lead;
    expect(positiveZero(s.d30Neural.recurrent.hidden)&&positiveZero(s.starNeural.recurrent.hidden)
        &&positiveZero(s.d30Neural.condition.currentScale)&&positiveZero(s.d30Neural.condition.currentOffset)
        &&positiveZero(s.starNeural.condition.currentScale)&&positiveZero(s.starNeural.condition.currentOffset),"both Mac hidden/current conditions reset to +0 without audio advance");
    if(kind==Kind::fresh)expect(positiveZero(s.d30Neural.recurrent.scratch)&&positiveZero(s.starNeural.recurrent.scratch),"fresh OWN storage policy initializes scratch");
    else expect(same(s.d30Neural.recurrent.scratch,before.d30Neural.recurrent.scratch)&&same(s.starNeural.recurrent.scratch,before.starNeural.recurrent.scratch),"all128floatwords/512B scratch perMacnetwork survive warm bitwise");
    expect(pt::recurrenceSame(s.lead.front,leadBefore.front)&&pt::recurrenceSame(s.lead.back,leadBefore.back)
        &&pt::recurrenceSame(s.lead.alternateFront,leadBefore.alternateFront)&&pt::recurrenceSame(s.lead.alternateBack,leadBefore.alternateBack)
        &&same(s.lead.alignment,leadBefore.alignment),"Lead recurrent/current conditioning/scratch/internal ring history preserved");
    for(unsigned i=0;i<3;++i)expect(positiveZero(s.router.alignment[i].samples)
        &&s.router.alignment[i].writeIndex==(kind==Kind::fresh?0:before.router.alignment[i].writeIndex)
        &&s.router.alignment[i].delaySamples==(kind==Kind::fresh?0:before.router.alignment[i].delaySamples),"Router clears outer histories even warm, with correct index/delay mask");
    expect(d30Opaque(s.d30Owner,before.d30Owner)&&starOpaque(s.starOwner,before.starOwner),"owner descriptor/opaque bytes preserved, fresh modes/steps are operational fields");
    expect(actual.intact()&&expected.intact()&&fpcr()==mode,"lifecycle/ref inherit FPCR and preserve redzones");
}
void continuation(Fixture& a,Fixture& b,unsigned seed,std::uint64_t mode){
    for(unsigned block=0;block<8;++block){std::array<float,32> x{},y{};std::uint32_t word=0x1953b7a1+seed*7919+block*31;
        for(unsigned i=0;i<32;++i)x[i]=y[i]=pt::random(word,.1f);bool ok,ref;
        {Observe observe;ok=mac::processPreparedD30StarAmpBlock32(x.data(),pt::modelData,a.state.value,a.work.value);
            ref=mac::processPreparedD30StarAmpBlock32(y.data(),pt::modelData,b.state.value,b.work.value);}
        ++activePairs;expect(ok&&ref&&same(x,y)&&same(a.state.value,b.state.value),"prepared lifecycle routes match through real driver; shared body leaves, no new Original oracle");
        bool finite=true;for(float sample:x)finite&=std::isfinite(sample);
        expect(finite&&a.intact()&&b.intact()&&fpcr()==mode,"continuation finite with canaries and inherited FPCR");
    }
}
void corpus(std::uint64_t mode){
    for(unsigned selected=0;selected<3;++selected)for(unsigned path=0;path<2;++path)for(unsigned seed=0;seed<3;++seed){
        pt::Guarded<Slice> p;makeSlice(p.value,path,seed);const auto v=values(selected,seed);
        {Fixture a,b;freshStorage(a,seed);std::memcpy(&b,&a,sizeof(a));compare(a,b,Kind::fresh,p.value,v,mode);continuation(a,b,seed,mode);}
        for(Kind kind:{Kind::keep,Kind::batch}){Fixture a,b;makeWarm(a,p.value,selected,path,seed);std::memcpy(&b,&a,sizeof(a));
            auto next=values((selected+seed)%3,seed+1);next[4]=6;next[12]=-6;next[13]=.78f;
            compare(a,b,kind,p.value,next,mode);continuation(a,b,100+seed,mode);}
        expect(p.intact(),"Lead slice redzones unchanged");
    }
}
void wrongOrders(std::uint64_t mode){
    {
        Fixture a,b,wrong;Slice p;makeWarm(a,p,0,1,41);auto& s=a.state.value;
        s.d30Owner.audio[0].target=s.d30Owner.audio[0].current=s.starOwner.audio[0].target=s.starOwner.audio[0].current=0;
        s.d30Owner.outputGain={.4f,1,32};s.starOwner.outputGain={.6f,1,64};
        std::memcpy(&b,&a,sizeof(a));std::memcpy(&wrong,&a,sizeof(a));auto v=values(0,0);v[4]=v[12]=6;
        compare(a,b,Kind::batch,p,v,mode);require(reference(wrong.state.value,nullptr,&v,pt::modelData,1));
        expect(!same(a.state.value,wrong.state.value)&&a.state.value.d30Owner.outputGain.current==1
            &&a.state.value.starOwner.outputGain.current==1&&a.state.value.d30Owner.outputGain.remainingSamples>0
            &&wrong.state.value.d30Owner.outputGain.remainingSamples==0,"OLD Audio presnap retains old current and schedules new Output; second/late snap wrongly erases ramp");++wrongOrderWitnesses;
    }
    for(unsigned pending=0;pending<2;++pending){
        Fixture a,b,wrong;Slice p;makeWarm(a,p,0,0,42+pending);auto& r=a.state.value.router;
        r.currentModel=pending?2:0;r.requestedModel=0;r.pending=pending;
        for(unsigned i=0;i<3;++i)r.modelFade[i]={float(i==r.currentModel),float(i==r.currentModel),64};
        std::memcpy(&b,&a,sizeof(a));std::memcpy(&wrong,&a,sizeof(a));auto v=values(1,0);
        compare(a,b,Kind::batch,p,v,mode);require(reference(wrong.state.value,nullptr,&v,pt::modelData,2));
        expect(a.state.value.router.currentModel==0&&a.state.value.router.requestedModel==1
            &&wrong.state.value.router.currentModel==1&&!same(a.state.value.router,wrong.state.value.router),"Router snap OLD requested before selector force differs from late snap, with both pending states");++wrongOrderWitnesses;
    }
}
void reject(Fixture& f,Kind kind,const Slice& p,const Values& v,std::uint64_t mode,const char* message,const pe::StarModelData& model=pt::modelData){
    const auto before=f.state.value;const auto workAudio=f.work.value.audio;const auto ps=p;const auto vs=v;const auto ms=digest(model);
    expect(!apply(f,kind,p,v,model)&&same(f.state.value,before),message);++rejections;
    expect(same(f.work.value.audio,workAudio)&&same(p,ps)&&same(v,vs)&&digest(model)==ms&&f.intact()&&fpcr()==mode,"rejection preserves whole caller/input/model/Work.audio/redzones/FPCR");
}
void negatives(std::uint64_t mode){
    for(unsigned id=0;id<24;++id){Fixture f;Slice p;makeWarm(f,p,0,0,50);auto v=values(0,0);v[id]=f32(0x7fc12345);
        reject(f,Kind::batch,p,v,mode,"each nonfinite physical lane rejects without event delivery");}
    {
        Fixture f;Slice p;makeWarm(f,p,0,0,51);auto v=values(0,0);v[0]=.81f;v[5]=.74f;v[23]=std::numeric_limits<float>::max();
        f.state.value.otherPublic[10].current=-std::numeric_limits<float>::max();
        reject(f,Kind::batch,p,v,mode,"last finite event computed-overflow rejects after earlier staged events");
        expect(f.work.value.staged.d30Owner.publicD30[0].target==.81f&&f.work.value.staged.starOwner.publicStar[0].target==.74f,"last-event rejection witness: earlier candidate setters actually ran");
    }
    {
        Fixture f;Slice p;makeWarm(f,p,0,0,52);auto v=values(0,0);v[0]=.81f;v[4]=6;
        f.state.value.d30Owner.outputTiming.smoothingMilliseconds=std::numeric_limits<float>::max();
        reject(f,Kind::batch,p,v,mode,"late Mac callback scheduling overflow rejects without committing prepared candidate");
        expect(f.work.value.staged.d30Owner.nativeCurrent[0]==.81f&&positiveZero(f.work.value.staged.starNeural.recurrent.hidden),"late callback witness: D30 force and both neural effects ran");
    }
    {
        Fixture f;Slice p;makeWarm(f,p,0,0,53);auto v=values(0,0);v[0]=.81f;v[13]=.78f;f.state.value.lead.front.recurrent.hidden[0]=f32(0x7fc12345);
        reject(f,Kind::batch,p,v,mode,"late readiness used Lead hidden NaN rejects after all forces");
        expect(f.work.value.staged.d30Owner.nativeCurrent[0]==.81f&&f.work.value.staged.leadMaster.current==.78f
            &&f.work.value.staged.leadMaster.remaining==0&&f.work.value.staged.leadMaster.dirty==0
            &&f.work.value.staged.lead.backControls[1]==.78f,"readiness failure witness: prior Mac and Lead Master force/control delivery completed");
    }
    for(unsigned which=0;which<2;++which){Fixture f;Slice p;makeWarm(f,p,0,0,54);const auto v=values(0,0);
        if(which)f.state.value.router.alignment[1].writeIndex=128;else f.state.value.router.pending=2;
        reject(f,Kind::keep,p,v,mode,"invalid preserved Router cursor/pending cannot publish histories already cleared");
        expect(positiveZero(f.work.value.staged.router.alignment[0].samples),"Router rejection witness: candidate outer history clear occurred");}
    {
        Fixture f;Slice p;makeWarm(f,p,0,0,55);auto model=pt::modelData;model.network.outputBias=f32(0x80000000);const auto v=values(0,0);
        reject(f,Kind::keep,p,v,mode,"Star model outputBias -0 fails selected effect guard without model mutation",model);
        expect(positiveZero(f.work.value.staged.d30Neural.recurrent.hidden),"model rejection witness: earlier D30 prepare committed only inside Work");
    }
    {
        Fixture f;Slice p;makeWarm(f,p,0,0,56);auto model=pt::modelData;
        model.hyperBias[64]=std::numeric_limits<float>::max();
        // Force a deterministic positive input to last-layer first FMADD.
        for(unsigned i=0;i<32;++i)model.hyperWeights[224+i]=0;
        model.hyperBias[32]=1;
        model.hyperWeights[224+1024]=std::numeric_limits<float>::max();
        const auto v=values(0,0);
        reject(f,Kind::keep,p,v,mode,"finite but intentionally wrong-identity model with derived overflow rejects; OWN robustness only",model);
    }
    {
        Fixture f;Slice p;freshStorage(f,57);makeSlice(p,0,57);const auto v=values(0,0);p.lead.outputTiming.sampleRate=44100;
        reject(f,Kind::fresh,p,v,mode,"fresh Lead slice must already be48k, no silent PE retime");
    }
}
void domainDifference(std::uint64_t mode){
    Fixture keep,batch,expected;Slice p;makeWarm(keep,p,0,0,61);const auto v=values(0,0);
    {Observe observe;require(mac::setPreparedD30StarAmpTarget(keep.state.value,pe::AmpParameterId::cleanVolume,.81f));}
    keep.state.value.d30Owner.outputGain.current=f32(0x7fc12345);keep.state.value.d30Owner.outputGain.remainingSamples=f32(0x7f800000);
    keep.state.value.d30Owner.outputTiming.sampleRate=f32(0x7fc54321);
    std::memcpy(&batch,&keep,sizeof(keep));std::memcpy(&expected,&keep,sizeof(keep));
    compare(keep,expected,Kind::keep,p,v,mode);
    reject(batch,Kind::batch,p,v,mode,"batch complete setter rejects old gain/Fs before effects; keep-targets legitimately repairs discarded fields");
    expect(batch.state.value.d30Owner.publicD30[0].target==.81f&&batch.state.value.d30Owner.publicD30[0].dirty,"rejected lifecycle retains event accepted before its call");++domainWitnesses;
}
void aliases(std::uint64_t mode){
    Fixture f;Slice p;makeWarm(f,p,0,0,70);const auto v=values(0,0);std::memcpy(&f.work.value.staged,&f.state.value,sizeof(State));
    for(unsigned kind=0;kind<3;++kind){const auto before=f.work.value;bool accepted;
        {Observe observe;++entries;
            if(kind==0)accepted=mac::applyFreshPreparedD30StarAmpLifecycle(p,v,pt::modelData,f.work.value.staged,f.work.value);
            else if(kind==1)accepted=mac::applyWarmPreparedD30StarAmpLifecycle(pt::modelData,f.work.value.staged,f.work.value);
            else accepted=mac::applyWarmPreparedD30StarAmpLifecycle(v,pt::modelData,f.work.value.staged,f.work.value);}
        expect(!accepted&&same(f.work.value,before)&&f.intact()&&fpcr()==mode,"live State inside Work overlap rejects before stores");++rejections;
    }
}
} // namespace
void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(p&&countHeap)++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
int main(){RestoreFp restore;
    const auto d30=digest(mac::macD30ModelData()),star=digest(pt::modelData),lf=digest(pe::leadFrontModelData()),lb=digest(pe::leadBackModelData());
    const auto af=digest(pe::leadAlternateFrontModelData()),ab=digest(pe::leadAlternateBackModelData());
    for(std::uint64_t mode:{0ull,0x1000000ull}){fpcr(mode);
        phase="fresh/warm corpus";corpus(mode);phase="wrong-order witnesses";wrongOrders(mode);
        phase="atomic rejections";negatives(mode);phase="keep/batch admission domains";domainDifference(mode);
        phase="legitimate typed overlap";aliases(mode);
    }
    phase="final";expect(d30==digest(mac::macD30ModelData())&&star==digest(pt::modelData)&&lf==digest(pe::leadFrontModelData())
        &&lb==digest(pe::leadBackModelData())&&af==digest(pe::leadAlternateFrontModelData())&&ab==digest(pe::leadAlternateBackModelData()),"all six model hashes preserved");
    expect(news==0&&deletes==0,"zero ordinary C++ new/delete during observed lifecycle/reference/driver calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"lifecycle_entries\":%llu,\"reference_comparison_pairs\":%llu,\"fresh_pairs\":%llu,\"warm_pairs\":%llu,\"wrong_order_witnesses\":%llu,\"rejection_entries\":%llu,\"driver_continuation_pairs\":%llu,\"keep_batch_domain_witnesses\":%llu,\"new\":%llu,\"delete\":%llu,\"state_bytes\":%zu,\"work_bytes\":%zu,\"lead_slice_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"qualification\":\"OWN_explicit_prepared_d30mac_starmac_leadpe_fresh_warm_not_whole_Source_or_Native\",\"new_original_calls\":0}\n",
        failures?"false":"true",checks,failures,entries,referencePairs,freshPairs,warmPairs,wrongOrderWitnesses,rejections,activePairs,domainWitnesses,news.load(),deletes.load(),sizeof(State),sizeof(Work),sizeof(Slice));
    return failures?1:0;
}
