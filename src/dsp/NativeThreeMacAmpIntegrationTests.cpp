#include "NativeSignalPath.hpp"
#include "NativeAudioAdapter.hpp"
#include "NativeMacFpScope.hpp"
#include "amps/mac/RecoveredMacD30Model.hpp"
#include "eq/mac/RecoveredMacEqFpScope.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <vector>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error OWN Native Mac amp integration requires Apple ARM64.
#endif
using namespace reloaded::dsp;
namespace mac=amps::mac;
namespace reloaded::dsp {
static mac::PreparedMacAmpModels ampModels() noexcept {return {amps::starModelData(),{amps::leadFrontModelData(),amps::leadBackModelData(),amps::leadAlternateFrontModelData(),amps::leadAlternateBackModelData()}};}
struct NativeThreeMacAmpIntegrationTestAccess {
    static auto& states(NativeSignalPath& p){return p.completeMacAmplifiers->states;}
    static auto& work(NativeSignalPath& p){return p.completeMacAmplifiers->work;}
    static auto& cache(NativeSignalPath& p){return p.completeMacAmplifiers->cache;}
    static const auto& legacy(const NativeSignalPath& p){return p.amplifiers;}
    static bool valid(const NativeSignalPath& p){return p.amplifiersValid;}
    static auto mixedDigest(const NativeSignalPath& p){std::array<unsigned char,32> h{};CC_SHA256(p.macAmplifiers.get(),sizeof(*p.macAmplifiers),h.data());return h;}
    static std::size_t storageBytes(){return sizeof(NativeSignalPath::CompleteMacAmplifierStorage);}
    // Independent explicit composition of the already-qualified surrounding
    // stages. Its amp inputs/outputs are NOT treated as bit-transparent bypass.
    // Only the reference amp is supplied separately, initialized by two
    // qualified full-Mac mono lifecycles, not Native's storage/helper.
    static bool referenceGraph(NativeSignalPath& p,float* left,float* right,
        amps::mac::PreparedMacAmpStatePair* states,
        std::array<amps::mac::PreparedMacAmpWork,2>* work){
        const auto clock=p.modulationContext;float* channels[]{left,right};
        std::array<float,32> sidechain;
        for(unsigned ch=0;ch<(p.controls.monoInput?1u:2u);++ch){
            auto* samples=channels[ch];std::array<float,32> detector;std::copy_n(samples,32,detector.data());
            p.processTuner(ch,samples);
            if(p.controls.gateEnabled)gate::processInputGateBlock32(samples,detector.data(),p.inputGate[ch]);
            if(ch==0)std::copy_n(samples,32,sidechain.data());
            transpose::processTransposeBlock32(samples,(*p.pitch)[ch]);p.inputGain[ch].processBlock32(samples);
            compressor::processCompMonoBlock32(samples,p.compressors[ch]);
            drives::processProteinMonoBlock32(samples,p.protein[ch]);drives::processDrive1981MonoBlock32(samples,p.drive1981[ch]);
            mod::processModMonoClockedBlock32(samples,p.modulation[ch],p.modulationClocks[ch],&clock);
        }
        if(states){const NativeMacFpScope fp;
            for(unsigned ch=0;ch<(p.controls.monoInput?1u:2u);++ch)
                if(!amps::mac::processPreparedMacAmpBlock32(channels[ch],ampModels(),(*states)[ch],(*work)[ch]))return false;
        }
        if(p.controls.monoInput)std::copy_n(left,32,right);
        if(p.controls.cabinetEnabled)cab::processCustomCabBlock32(left,right,*p.cabinet);
        if(p.controls.equalizerProfile==NativeEqProfile::macArm64){const eq::mac::EqFpScope fp;
            eq::mac::processStereoEqBlock32(left,right,p.macEqualizer);
        }else eq::processStereoEqBlock32(left,right,p.equalizer);
        if(p.controls.monoInput){
            std::array<float,32> wetLeft;std::copy_n(left,32,wetLeft.data());auto wetRight=sidechain;
            doubler::processDoublerGraphMutedBlock32(wetLeft.data(),wetRight.data(),*p.doublerProcessor,p.doublerMute);
            doubler::DoublerGraphMuteScratch scratch;
            if(doubler::beginDoublerGraphMuteBlock32(left,right,p.doublerDryMute,scratch)){
                p.doublerDryGain[0].processBlock32(left);p.doublerDryGain[1].processBlock32(right);}
            doubler::finishDoublerGraphMuteBlock32(left,right,p.doublerDryMute,scratch);
            for(unsigned i=0;i<32;++i){left[i]=left[i]+wetLeft[i];right[i]=right[i]+wetRight[i];}
        }
        p.tapeDelay->processBlock32(left,right);p.reverb->processBlock32(left,right);
        p.metronomeClock.quarterTicks=metronome::metronomeClockTicks(p.metronomeTransport);
        p.metronomeValid=metronome::processMetronomeBlock32(left,right,p.metronomeState,p.metronomeClock);
        p.metronomeClock.resync=0;
        if(p.metronomeClock.playing)metronome::advanceMetronomeClockFrames(p.metronomeTransport,32);
        p.modulationContext.resync=0;p.modulationContext.seconds+=32.*(1./48000.);
        p.modulationContext.quarterTicks=metronome::metronomeClockTicks(p.metronomeTransport);
        p.outputGain[0].processBlock32(left);p.outputGain[1].processBlock32(right);return p.metronomeValid;
    }
};
}
namespace {
using Access=NativeThreeMacAmpIntegrationTestAccess;
using States=mac::PreparedMacAmpStatePair;
using Cache=mac::PreparedMacAmpPairControlCache;
using Values=mac::PreparedMacAmpPhysical24;
using Audio=std::array<std::array<float,32>,2>;
std::atomic<bool> tracking{false};
std::atomic<unsigned long long> allocations{0},deallocations{0};
unsigned long long checks=0,nativeBlocks=0,referenceMonoBlocks=0,snapshotPairs=0,adapterCases=0,adapterHostFrames=0;
const char* phase="start";
void require(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
template<class T>bool same(const T& a,const T& b){return std::memcmp(&a,&b,sizeof(T))==0;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0"::"r"(x):"memory");}
struct RestoreFp {std::uint64_t saved=fpcr();~RestoreFp(){fpcr(saved);}};
struct CountHeap {CountHeap(){tracking=true;}~CountHeap(){tracking=false;}};
float f32(std::uint32_t x){float y;std::memcpy(&y,&x,4);return y;}
bool finite(const Audio& audio){for(const auto& ch:audio)for(float x:ch)if(!std::isfinite(x))return false;return true;}
bool zero(const Audio& audio){for(const auto& ch:audio)for(float x:ch)if(x!=0.f)return false;return true;}
void input(Audio& a,unsigned block){for(unsigned ch=0;ch<2;++ch)for(unsigned i=0;i<32;++i)
    a[ch][i]=.012f*std::sin(float(block*32+i+1)*(.037f+float(ch)*.011f))+.00017f*float(ch+1);}
NativeSignalParameters parameters(unsigned selected=0){
    NativeSignalParameters p;p.amplifierProfile=NativeAmpProfile::macArm64;p.selectedAmp=int(selected);
    p.pedalsEnabled=false;p.gateEnabled=false;p.cabinetEnabled=false;p.equalizer.bypassed=true;
    p.tapeDelay.active=false;p.reverb.active=false;p.metronome.active=false;p.tuner.enabled=0.f;
    p.d30={.41f,.63f,.22f,.37f};p.star={.53f,.34f,.39f,.61f,.27f,.66f,1.f};
    p.lead={.31f,.48f,1.f,0.f,.62f,.28f,.59f,.71f,.44f,.25f,1.f};
    p.d30OutputDecibels=-1.5f;p.starOutputDecibels=-3.f;p.leadOutputDecibels=-2.f;
    return p;
}
Values values(const NativeSignalParameters& p){return {{
    p.d30.volume,p.d30.bass,p.d30.cut,p.d30.master,p.d30OutputDecibels,
    p.star.gain,p.star.master,p.star.treble,p.star.middle,p.star.bass,p.star.presence,p.star.mode,p.starOutputDecibels,
    p.lead.master,p.lead.presence,p.lead.bright,p.lead.shift,p.lead.gain,p.lead.bass,p.lead.middle,p.lead.treble,p.lead.volume,
    p.leadOutputDecibels,float(p.selectedAmp)}};}
void assign(NativeSignalParameters& p,unsigned id,float v){switch(id){
    case 0:p.d30.volume=v;break;case 1:p.d30.bass=v;break;case 2:p.d30.cut=v;break;case 3:p.d30.master=v;break;
    case 4:p.d30OutputDecibels=v;break;case 5:p.star.gain=v;break;case 6:p.star.master=v;break;
    case 7:p.star.treble=v;break;case 8:p.star.middle=v;break;case 9:p.star.bass=v;break;case 10:p.star.presence=v;break;
    case 11:p.star.mode=v;break;case 12:p.starOutputDecibels=v;break;case 13:p.lead.master=v;break;
    case 14:p.lead.presence=v;break;case 15:p.lead.bright=v;break;case 16:p.lead.shift=v;break;
    case 17:p.lead.gain=v;break;case 18:p.lead.bass=v;break;case 19:p.lead.middle=v;break;
    case 20:p.lead.treble=v;break;case 21:p.lead.volume=v;break;case 22:p.leadOutputDecibels=v;break;
    default:p.selectedAmp=int(v);break;}}
struct Reference {
    std::unique_ptr<NativeSignalPath> outer=std::make_unique<NativeSignalPath>();
    States state,saved;
    Cache cache,savedCache;
    std::array<mac::PreparedMacAmpWork,2> work;
    std::array<amps::AutomatedAmpComboState,2> legacy,savedLegacy;
    Reference(){std::memset(&state,0,sizeof(state));std::memset(&saved,0,sizeof(saved));
        std::memset(&cache,0,sizeof(cache));std::memset(&savedCache,0,sizeof(savedCache));
        std::memset(&work,0,sizeof(work));
        std::memset(&legacy,0,sizeof(legacy));std::memset(&savedLegacy,0,sizeof(savedLegacy));}
};
void accept(const Values& v,Cache& c){c.physical=v;c.valid=true;}
void referencePrepare(const NativeSignalParameters& p,Reference& r){
    auto outer=p;outer.amplifierProfile=NativeAmpProfile::windowsPe;outer.ampEnabled=false;
    r.outer->prepare(48000,outer);
    const NativeMacFpScope fp;const auto v=values(p);
    std::memset(&r.state,0,sizeof(r.state));std::memset(&r.cache,0,sizeof(r.cache));
    for(unsigned ch=0;ch<2;++ch)
        require(mac::applyFreshPreparedMacAmpLifecycle(v,ampModels(),r.state[ch],r.work[ch]),"independent full-Mac mono fresh accepts Native inputs");
    accept(v,r.cache);
}
void referenceSet(const NativeSignalParameters& p,Reference& r){
    auto outer=p;outer.amplifierProfile=NativeAmpProfile::windowsPe;outer.ampEnabled=false;
    r.outer->setParameters(outer);
    const NativeMacFpScope fp;const auto v=values(p);
    for(unsigned ch=0;ch<2;++ch)for(unsigned id=0;id<24;++id)if(v[id]!=r.cache.physical[id])
        require(mac::setPreparedMacAmpTarget(r.state[ch],static_cast<amps::AmpParameterId>(id),v[id]),"independent mono setter accepts");
    accept(v,r.cache);
}
void compareState(NativeSignalPath& path,const Reference& r){
    require(Access::valid(path),"Native Mac amp epoch valid");
    require(same(Access::states(path),r.state),"all78448 Native amp State bytes match qualified independent mono composition");
    require(same(Access::cache(path),r.cache),"all100 Native cache bytes match accepted raw physical snapshot");
}
void prepare(NativeSignalPath& path,const NativeSignalParameters& p,Reference& r,std::uint64_t mode){
    {const CountHeap heap;path.prepare(48000,p);referencePrepare(p,r);}
    compareState(path,r);require(fpcr()==mode,"Native/reference fresh preserve caller FPCR");
    for(const auto& s:Access::states(path))require(s.router.currentModel==0&&s.router.requestedModel==unsigned(p.selectedAmp)
        &&s.router.pending==unsigned(p.selectedAmp!=0),"Native uses fresh once: old route0 stays current until actual processing");
}
void snapshot(NativeSignalPath& path,const NativeSignalParameters& p,Reference& r,std::uint64_t mode){
    {const CountHeap heap;path.setParameters(p);referenceSet(p,r);}
    compareState(path,r);require(fpcr()==mode,"Native/reference snapshot preserve caller FPCR");++snapshotPairs;
}
void block(NativeSignalPath& path,Reference& r,unsigned serial,std::uint64_t mode,bool mono=false){
    Audio actual;input(actual,serial);auto expected=actual;
    {const CountHeap heap;
        require(Access::referenceGraph(*r.outer,expected[0].data(),expected[1].data(),&r.state,&r.work),"explicit qualified pre/mono-amp/post composition accepts");
        referenceMonoBlocks+=mono?1:2;
        require(path.processStereoBlock32(actual[0].data(),actual[1].data()),"real Native graph Mac amp block accepts");}
    ++nativeBlocks;compareState(path,r);
    require(same(actual,expected),"Native PCM equals explicit qualified surrounding stages and two/one mono amps without fitting");
    require(finite(actual)&&fpcr()==mode,"Native graph output finite and caller FPCR restored");
}
void bypassCompositionWitness(std::uint64_t mode){
    auto path=std::make_unique<NativeSignalPath>();auto reference=std::make_unique<NativeSignalPath>();auto p=parameters();p.ampEnabled=false;
    {const CountHeap heap;path->prepare(48000,p);reference->prepare(48000,p);}
    bool notIdentity=false;
    for(unsigned b=0;b<64;++b){Audio actual;input(actual,b);auto expected=actual;const auto original=actual;
        {const CountHeap heap;require(Access::referenceGraph(*reference,expected[0].data(),expected[1].data(),nullptr,nullptr),"explicit bypass reference accepts");
            require(path->processStereoBlock32(actual[0].data(),actual[1].data()),"bypassed Native fixture accepts");}
        require(same(actual,expected),"explicit pre/post composition exactly matches real bypass graph without calibration");notIdentity=notIdentity||!same(actual,original);}
    require(notIdentity&&fpcr()==mode,"bypass composition is verified nonidentity and preserves FPCR");
}
void stereoIntegration(std::uint64_t mode){
    for(unsigned model=0;model<3;++model){auto path=std::make_unique<NativeSignalPath>();auto r=std::make_unique<Reference>();auto p=parameters(model);
        std::memcpy(&r->savedLegacy,&Access::legacy(*path),sizeof(r->savedLegacy));const auto oldMixed=Access::mixedDigest(*path);prepare(*path,p,*r,mode);
        for(unsigned b=0;b<256;++b)block(*path,*r,b,mode);
        for(const auto& s:Access::states(*path))require(s.router.currentModel==model,"requested Native model really becomes active");
        for(unsigned id=0;id<24;++id){const auto old=values(p);float v=.79f;
            if(id==4||id==12||id==22)v=-4.25f;
            if(id==11)v=2.f;if(id==15)v=0.f;if(id==16)v=1.f;if(id==23)v=float((p.selectedAmp+1)%3);
            require(old[id]!=v,"every public control witness changes a request");assign(p,id,v);snapshot(*path,p,*r,mode);
            std::memcpy(&r->saved,&r->state,sizeof(r->saved));snapshot(*path,p,*r,mode);
            require(same(r->saved,Access::states(*path)),"duplicate UI snapshot cannot tick or rearm Native amp nodes");block(*path,*r,300+id,mode);
        }
        p.d30.master=.21f;p.star.master=.22f;p.lead.master=.23f;snapshot(*path,p,*r,mode);
        for(unsigned tick=1;tick<=257;++tick){snapshot(*path,p,*r,mode);block(*path,*r,400+tick,mode);
            for(const auto& s:Access::states(*path))require(s.d30Owner.publicD30[3].remaining==(tick<256?256-tick:0)
                &&s.starOwner.mono[1].remaining==(tick<96?96-tick:0)&&s.lead.owner.controls.external[0].remaining==(tick<96?96-tick:0),"Native duplicate snapshots preserve256/96/96 progress");}
        require(same(r->savedLegacy,Access::legacy(*path))&&Access::mixedDigest(*path)==oldMixed,"complete Mac prepare/snapshot/process never touches dormant PE or mixed Mac owners");
        // Explicit own Native prepare reconstructs numeric amps. It does not
        // select the separate warm helper or infer a Source warm reset.
        prepare(*path,p,*r,mode);block(*path,*r,900,mode);
        Access::states(*path)[0].d30Neural.recurrent.hidden[0]=std::numeric_limits<float>::quiet_NaN();
        {const CountHeap heap;path->recoverFromNonFinite();referencePrepare(p,*r);}
        compareState(*path,*r);block(*path,*r,901,mode);
    }
}
void monoBypassAndProfiles(std::uint64_t mode){
    auto path=std::make_unique<NativeSignalPath>();auto r=std::make_unique<Reference>();auto p=parameters(2);p.monoInput=true;
    prepare(*path,p,*r,mode);std::memcpy(&r->saved,&r->state,sizeof(r->saved));
    for(unsigned b=0;b<96;++b)block(*path,*r,1000+b,mode,true);
    require(same(Access::states(*path)[1],r->saved[1])&&!same(Access::states(*path)[0],r->saved[0]),"logical mono advances only left Mac amp; right has no tick");
    p.monoInput=false;p.ampEnabled=false;prepare(*path,p,*r,mode);
    std::memcpy(&r->saved,&r->state,sizeof(r->saved));
    for(unsigned b=0;b<32;++b){Audio a;input(a,b);auto expected=a;{const CountHeap heap;
        require(Access::referenceGraph(*r->outer,expected[0].data(),expected[1].data(),nullptr,nullptr),"explicit surrounding graph advances during amp bypass");
        require(path->processStereoBlock32(a[0].data(),a[1].data()),"amp bypass accepts graph");}
        require(same(a,expected),"amp bypass preserves exact surrounding graph composition");}
    require(same(Access::states(*path),r->saved),"bypassed amp does not advance either State");
    p.d30.master=.77f;snapshot(*path,p,*r,mode);p.ampEnabled=true;snapshot(*path,p,*r,mode);block(*path,*r,1200,mode);
    std::memcpy(&r->saved,&Access::states(*path),sizeof(r->saved));p.amplifierProfile=NativeAmpProfile::windowsPe;
    {const CountHeap heap;path->setParameters(p);Audio a;input(a,1);require(path->processStereoBlock32(a[0].data(),a[1].data()),"return to explicit PE profile accepts");}
    require(same(Access::states(*path),r->saved),"PE profile leaves dormant Mac storage intact");
    p.amplifierProfile=NativeAmpProfile::macArm64;
    {const CountHeap heap;path->setParameters(p);referencePrepare(p,*r);}compareState(*path,*r);block(*path,*r,1201,mode);
    // Old mixed profile remains a real selectable regression path.
    std::memcpy(&r->saved,&Access::states(*path),sizeof(r->saved));p.amplifierProfile=NativeAmpProfile::macD30StarLeadPe;
    {const CountHeap heap;path->setParameters(p);Audio a;input(a,1202);require(path->processStereoBlock32(a[0].data(),a[1].data()),"old mixed profile still processes");}
    require(same(Access::states(*path),r->saved),"old mixed profile never advances complete Mac storage");
    p.amplifierProfile=NativeAmpProfile::macArm64;
    {const CountHeap heap;path->setParameters(p);referencePrepare(p,*r);}compareState(*path,*r);block(*path,*r,1203,mode);
    for(unsigned which=0;which<2;++which){auto bad=p;
        if(which==0)bad.lead.internalContinuous=.7f;else bad.lead.internalBoolean=0.f;
        const auto before=Access::states(*path);const auto cache=Access::cache(*path);
        {const CountHeap heap;path->setParameters(bad);}
        require(!Access::valid(*path)&&same(before,Access::states(*path))&&same(cache,Access::cache(*path)),"nondefault OWN-only internal control is explicitly rejected without public/cache mutation");
        Audio a;input(a,1230+which);{const CountHeap heap;require(!path->processStereoBlock32(a[0].data(),a[1].data()),"unsupported complete Mac internal config fails closed");}
        require(zero(a),"unsupported internal config is muted");
        {const CountHeap heap;path->prepare(48000,bad);}require(!Access::valid(*path)&&same(before,Access::states(*path)),"unsupported internal prepare also rejects before amp state writes");
        prepare(*path,p,*r,mode);
    }
}
void rejectionAndRecovery(std::uint64_t mode){
    auto path=std::make_unique<NativeSignalPath>();auto r=std::make_unique<Reference>();auto p=parameters();prepare(*path,p,*r,mode);
    Access::states(*path)[1].d30Owner.outputGain.current=f32(0x7fc12345);
    std::memcpy(&r->saved,&Access::states(*path),sizeof(r->saved));r->savedCache=Access::cache(*path);
    Audio a;input(a,1);{const CountHeap heap;require(!path->processStereoBlock32(a[0].data(),a[1].data()),"late right Mac amp rejection propagates through real graph");}
    require(zero(a)&&!Access::valid(*path)&&same(Access::states(*path),r->saved)&&same(Access::cache(*path),r->savedCache),"right rejection preserves pair/cache and mutes both graph outputs");
    require(!same(Access::work(*path).candidate[0],r->saved[0]),"left candidate actually advanced before right guard");
    {const CountHeap heap;path->setParameters(p);}require(!Access::valid(*path),"ordinary snapshot does not clear rejected amp epoch");
    prepare(*path,p,*r,mode);block(*path,*r,1300,mode);
    Access::states(*path)[1].otherPublic[0].mode=7;p.d30.volume=.72f;p.star.gain=.69f;p.lead.master=.63f;
    std::memcpy(&r->saved,&Access::states(*path),sizeof(r->saved));r->savedCache=Access::cache(*path);
    {const CountHeap heap;path->setParameters(p);}
    require(!Access::valid(*path)&&same(Access::states(*path),r->saved)&&same(Access::cache(*path),r->savedCache),"late right snapshot false preserves pair and last-accepted raw cache");
    require(Access::work(*path).candidate[1].d30Owner.publicD30[0].target==.72f
        &&Access::work(*path).candidate[1].starOwner.publicStar[0].target==.69f,"right snapshot prefix reaches D30/Star before invalid Lead13");
    input(a,2);{const CountHeap heap;require(!path->processStereoBlock32(a[0].data(),a[1].data()),"rejected snapshot invalidates graph epoch");}require(zero(a),"invalid epoch returns silence");
    prepare(*path,p,*r,mode);block(*path,*r,1301,mode);
    for(unsigned id=0;id<25;++id){const auto good=parameters();auto bad=good;
        if(id<23)assign(bad,id,std::numeric_limits<float>::quiet_NaN());
        else if(id==23)bad.lead.internalContinuous=std::numeric_limits<float>::infinity();
        else bad.lead.internalBoolean=-std::numeric_limits<float>::infinity();
        prepare(*path,good,*r,mode);std::memcpy(&r->saved,&Access::states(*path),sizeof(r->saved));r->savedCache=Access::cache(*path);
        {const CountHeap heap;path->setParameters(bad);}require(!Access::valid(*path)&&same(Access::states(*path),r->saved)&&same(Access::cache(*path),r->savedCache),"all23 floating public and two internal nonfinite snapshot inputs reject before setters");
        {const CountHeap heap;path->prepare(48000,bad);}require(!Access::valid(*path)&&fpcr()==mode,"nonfinite prepare refuses full Mac lifecycle and preserves FPCR");
    }
    p=parameters();p.amplifierProfile=static_cast<NativeAmpProfile>(255);
    {const CountHeap heap;path->prepare(48000,p);input(a,3);require(!path->processStereoBlock32(a[0].data(),a[1].data()),"unknown active profile rejected");}require(zero(a),"unknown active profile produces silence");
    p.ampEnabled=false;{const CountHeap heap;path->setParameters(p);input(a,4);require(path->processStereoBlock32(a[0].data(),a[1].data()),"unsupported dormant amp profile may be bypassed");}
    p=parameters();{const CountHeap heap;path->prepare(44100,p);input(a,5);require(!path->processStereoBlock32(a[0].data(),a[1].data()),"Mac graph cannot run at unqualified internal rate");}
    require(zero(a)&&fpcr()==mode,"unsupported internal rate muted and FPCR preserved");
}
void adapterIntegration(std::uint64_t mode){
    constexpr unsigned frames=16384,eventFrame=8192;
    std::array<std::vector<float>,6> data;for(auto& a:data)a.resize(frames);
    for(unsigned i=0;i<frames;++i){data[0][i]=.012f*std::sin(float(i+1)*.031f);data[1][i]=.008f*std::cos(float(i+1)*.019f);}
    for(unsigned rate:{32000u,44100u,48000u,88200u,96000u,176400u,192000u})for(unsigned model=0;model<3;++model){
        auto whole=std::make_unique<NativeAudioAdapter>();auto chunks=std::make_unique<NativeAudioAdapter>();auto p=parameters(model);p.resamplingProfile=NativeResamplingProfile::macArm64;
        {const CountHeap heap;require(whole->prepare(float(rate),p)&&chunks->prepare(float(rate),p),"both real Native adapters prepare Mac amp/rate");}
        auto render=[&](NativeAudioAdapter& adapter,unsigned offset,unsigned count,float* l,float* r,bool split){
            unsigned done=0,index=0;constexpr unsigned sizes[]{1,17,31,64,257};
            while(done<count){const unsigned n=split?std::min(count-done,sizes[index++%5]):count;
                adapter.processStereo(data[0].data()+offset+done,data[1].data()+offset+done,l+offset+done,r+offset+done,n);done+=n;}
        };
        {const CountHeap heap;
            render(*whole,0,eventFrame,data[2].data(),data[3].data(),false);render(*chunks,0,eventFrame,data[4].data(),data[5].data(),true);
            p.d30.master=.81f;p.star.master=.73f;p.lead.master=.69f;p.selectedAmp=(p.selectedAmp+1)%3;
            whole->setParameters(p);chunks->setParameters(p);
            render(*whole,eventFrame,frames-eventFrame,data[2].data(),data[3].data(),false);render(*chunks,eventFrame,frames-eventFrame,data[4].data(),data[5].data(),true);
        }
        require(std::memcmp(data[2].data(),data[4].data(),frames*4)==0&&std::memcmp(data[3].data(),data[5].data(),frames*4)==0,"real Mac amp adapters are bit-exact across host partitions and control boundary");
        require(whole->supported()&&chunks->supported()&&whole->graphRejectedBlocks()==0&&chunks->graphRejectedBlocks()==0
            &&whole->nonFiniteSamples()==0&&chunks->nonFiniteSamples()==0,"adapter rate/model stream remains accepted and finite");
        require(std::all_of(data[2].begin(),data[2].end(),[](float v){return std::isfinite(v);})
            &&std::any_of(data[2].begin(),data[2].end(),[](float v){return v!=0.f;}),"real Mac amp adapter returns finite nonzero PCM");
        auto bad=p;bad.d30.volume=std::numeric_limits<float>::quiet_NaN();
        {const CountHeap heap;whole->setParameters(bad);render(*whole,0,2048,data[2].data(),data[3].data(),false);}
        require(!whole->supported()&&whole->graphRejectedBlocks()==1&&whole->nonFiniteSamples()==0,"Mac amp snapshot refusal reaches adapter graph rejection latch, not NaN recovery");
        require(std::all_of(data[2].begin()+1536,data[2].begin()+2048,[](float v){return v==0.f;}),"adapter blocks queued old audio after graph refusal");
        auto retry=p;retry.amplifierProfile=NativeAmpProfile::windowsPe;
        {const CountHeap heap;whole->setParameters(retry);render(*whole,0,512,data[2].data(),data[3].data(),false);}
        require(!whole->supported()&&whole->graphRejectedBlocks()==1,"adapter rejected latch is not recovered by profile-change snapshot");
        {const CountHeap heap;require(whole->prepare(float(rate),p),"explicit adapter prepare restarts rejected epoch");render(*whole,0,2048,data[2].data(),data[3].data(),false);}
        require(whole->supported()&&whole->graphRejectedBlocks()==0&&whole->nonFiniteSamples()==0&&fpcr()==mode,"prepare recovers real adapter without allocation or FPCR leak");
        ++adapterCases;adapterHostFrames+=2*frames+4096+512;
    }
}
template<class T>auto digest(const T& v){std::array<unsigned char,CC_SHA256_DIGEST_LENGTH> h{};CC_SHA256(&v,sizeof(v),h.data());return h;}
auto models(){return std::array<std::array<unsigned char,CC_SHA256_DIGEST_LENGTH>,6>{{digest(amps::starModelData()),digest(mac::macD30ModelData()),
    digest(amps::leadFrontModelData()),digest(amps::leadBackModelData()),digest(amps::leadAlternateFrontModelData()),digest(amps::leadAlternateBackModelData())}};}
void* allocate(std::size_t n,std::size_t alignment=0){if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);if(!p)throw std::bad_alloc();return p;}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
}
void* operator new(std::size_t n){return allocate(n);}void* operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void* operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void* operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{RestoreFp restore;const auto modelHashes=models();
    require(NativeSignalParameters{}.amplifierProfile==NativeAmpProfile::windowsPe,"legacy default fixture remains explicitly PE");
    for(std::uint64_t mode:{0ull,0x1000000ull}){fpcr(mode);
        phase="bypass composition";bypassCompositionWitness(mode);phase="stereo integration";stereoIntegration(mode);
        phase="mono bypass profiles";monoBypassAndProfiles(mode);phase="rejection/recovery";rejectionAndRecovery(mode);
        phase="adapter seven rates";adapterIntegration(mode);}
    require(models()==modelHashes,"all six shared amp models remain bytewise immutable");
    require(allocations==0&&deallocations==0,"no observed common/sized/aligned C++ new/delete in prepare/set/process/recovery/reference calls");
    std::printf("{\"passed\":true,\"checks\":%llu,\"native_reference_blocks\":%llu,\"reference_mono_blocks\":%llu,\"snapshot_pairs\":%llu,\"adapter_rate_model_cases\":%llu,\"adapter_host_frames\":%llu,\"new\":%llu,\"delete\":%llu,\"offstack_storage_bytes\":%zu,\"fpcr_modes\":[0,16777216],\"new_original_calls\":0,\"scope\":\"OWN_real_NativeSignalPath_complete_three_Mac_amps_not_Source_full_chain_or_app_release\"}\n",
        checks,nativeBlocks,referenceMonoBlocks,snapshotPairs,adapterCases,adapterHostFrames,allocations.load(),deallocations.load(),Access::storageBytes());return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"FAIL [%s] after%llu checks: %s\n",phase,checks,e.what());return 1;}}
