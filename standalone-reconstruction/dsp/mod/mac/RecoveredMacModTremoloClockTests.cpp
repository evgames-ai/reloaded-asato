#include "RecoveredMacModTremoloClock.hpp"
#include "RecoveredMacModChorusLifecycle.hpp"
#include "RecoveredMacModClockVectors.hpp"
#include "MacClockContextVectors.hpp"
#include "../RecoveredModMono.hpp"
#include "../../NativeSignalPath.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iterator>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>

using namespace reloaded::dsp;
namespace reloaded::dsp {
struct NativeModulationContextTestAccess {
    static mod::ModMonoState& state(NativeSignalPath& p,unsigned c){return p.modulation[c];}
    static mod::mac::MacModTremoloClockRuntime& clock(NativeSignalPath& p,unsigned c){return p.modulationTremoloClocks[c];}
    static bool valid(const NativeSignalPath& p){return p.modulationValid;}
};
}
namespace {
namespace mc=mod::mac;
using Core=mod::ModTremoloCoreState;using Runtime=mc::MacModTremoloClockRuntime;
using Clock=mc::MacModClockState;using Timeline=mc::MacModClockTimeline;using Block=std::array<float,32>;
static_assert(sizeof(mod::ModMonoState)==19180&&sizeof(mod::ModChorusState)==16960&&sizeof(mod::ModTriangleState)==40);
unsigned checks=0;bool tracking=false;std::size_t allocations=0,deallocations=0;
void require(bool v,const char* message){++checks;if(!v)throw std::runtime_error(message);}
template<class To,class From>To bits(From x){static_assert(sizeof(To)==sizeof(From));To y;std::memcpy(&y,&x,sizeof(y));return y;}
float f(std::uint32_t x){return bits<float>(x);}double d(std::uint64_t x){return bits<double>(x);}
std::uint32_t w(float x){return bits<std::uint32_t>(x);}
template<class T>bool same(const T&a,const T&b){return std::memcmp(&a,&b,sizeof(T))==0;}
void* allocate(std::size_t n,std::size_t alignment=0){
    if(tracking)++allocations;void* p=nullptr;
    if(alignment){if(posix_memalign(&p,alignment,n?n:1))p=nullptr;}else p=std::malloc(n?n:1);
    if(!p)throw std::bad_alloc();return p;
}
void release(void* p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v){asm volatile("msr fpcr,%0"::"r"(v):"memory");}
struct CallerFpcr {std::uint64_t old;explicit CallerFpcr(std::uint64_t v):old(fpcr()){setFpcr(v);}~CallerFpcr(){setFpcr(old);}};
void prepare(Core& c,Runtime& t){require(mod::prepareModTremoloCoreMac(48000.f,.5f,.5f,c)
    &&mc::prepareMacModTremoloClock48k(c,t),"fresh primary clock prepare rejected");}
void assign(Clock& c,const mac_context_golden::Clock& v){
    c.sampleRate=f(v.fs);c.freeHertz=f(v.freeHz);c.syncHertz=f(v.syncHz);c.phaseOffset=f(v.offset);
    c.synced=v.synced;c.phase=f(v.phase);c.increment=f(v.inc);c.tempo=d(v.tempo);c.periodTicks=v.period;
}
void assign(Timeline& t,const mac_context_golden::Timeline& v){
    t.rateScale=v.rateScale;t.tempoScale=v.tempoScale;t.tempoDirty=v.dirty;
    t.baseTicks=v.ticks;t.baseFrames=v.frames;t.seekOriginTicks=v.origin;t.offsetFrames=v.offsetFrames;
}
void frozenEventGraphs(){
    require(std::size(mac_clock_golden::rates)==25&&std::size(mac_context_golden::rows)==24,"retained fixture census");
    for(unsigned i=0;i<std::size(mac_clock_golden::rates);++i){
        const auto& row=mac_clock_golden::rates[i];Core c;Runtime t;prepare(c,t);
        t.clock.sampleRate=44100.f;t.clock.tempo=d(row.tempo);t.clock.synced=1;c.voice.phase=.375f;
        const unsigned index=i<21?i:13;
        require(mc::setMacModTremoloClockNote(float(index),c,t)&&t.clock.periodTicks==row.period
            &&w(t.clock.syncHertz)==row.noteHz&&w(c.voice.increment)==row.noteInc&&c.voice.phase==.375f,
            "E note route lost reciprocal-first words or preserved phase");
        t.clock.synced=0;
        require(mc::setMacModTremoloClockSync(1.f,c,t,nullptr)&&w(t.clock.syncHertz)==row.syncHz
            &&w(c.voice.increment)==row.syncInc&&c.voice.phase==0.f,"E changed sync route lost direct frequency/phase projection");
        require(mc::setMacModTremoloClockHertz(6000.f,c,t)&&w(t.clock.syncHertz)==row.syncHz
            &&w(c.voice.increment)==row.syncInc&&c.frequency==6000.f&&t.clock.freeHertz==6000.f,
            "E free callback did not refresh DIRECT sync graph or Core projection");
    }
    for(const auto& row:mac_clock_golden::freePhases){
        Core c;Runtime t;prepare(c,t);t.clock.synced=1;t.clock.freeHertz=f(row.hz);t.clock.phaseOffset=f(row.offset);
        mod::ModSourceClock source;source.seconds=d(row.seconds);
        require(mc::setMacModTremoloClockSync(0.f,c,t,&source)&&w(c.voice.phase)==row.fused,
            "free sync toggle lost independent FMA64 phase words");
    }
    for(const auto& row:mac_context_golden::rows){
        Core c;Runtime t;std::memset(&t,0xa5,sizeof(t));assign(t.clock,row.before);assign(t.timeline,row.beforeTimeline);
        c.voice.phase=f(row.before.phase);c.voice.increment=f(row.before.inc);
        auto expected=t;assign(expected.clock,row.after);assign(expected.timeline,row.afterTimeline);
        mod::ModSourceClock source;std::memset(&source,0x69,sizeof(source));source.playing=row.context.playing;
        source.resync=row.context.resync;source.bpm=d(row.context.bpm);source.seconds=d(row.context.seconds);source.quarterTicks=row.context.quarter;
        const auto before=source;
        require(mc::beginMacModTremoloClockBlock(c,t,row.context.present?&source:nullptr),"retained context row rejected by T bridge");
        require(same(t,expected)&&w(c.voice.phase)==row.after.phase&&w(c.voice.reportedPhase)==row.after.phase
            &&w(c.voice.increment)==row.after.inc&&same(source,before),"context-before-voice bridge lost clock/timeline words/padding or mutated source");
    }
}
void phaseOrderAndGuards(){
    Core c;Runtime t;prepare(c,t);t.clock.periodTicks=2000;t.clock.phaseOffset=.5f;
    const auto maximum=std::numeric_limits<std::int64_t>::max();
    t.timeline.baseTicks=maximum-100;t.timeline.seekOriginTicks=maximum-500;
    auto e=t.clock,chorus=t.clock;const auto old=e;
    require(!mc::setMacModPreparedClockSynced(e,t.timeline,1.f,nullptr,mc::MacModSyncPhaseOrder::tremolo)&&same(e,old),
        "E overflow order was silently replaced by C order");
    require(mc::setMacModPreparedClockSynced(chorus,t.timeline,1.f,nullptr,mc::MacModSyncPhaseOrder::chorus)
        &&w(chorus.phase)==0x3f333333u&&chorus.syncHertz==48.f,"C valid relative-first order inherited an E overflow rejection");
    prepare(c,t);c.voice.phase=.375f;
    require(mc::setMacModTremoloClockSync(.5f,c,t,nullptr)&&t.clock.synced==0&&c.voice.phase==.375f,
        "sync used gate ties-away rather than strict >.5");
    require(mc::setMacModTremoloClockSync(f(0x3f000001u),c,t,nullptr)&&t.clock.synced==1&&c.voice.phase==0.f,
        "sync strict upper neighbor failed phase projection");
    t.clock.sampleRate=std::numeric_limits<float>::quiet_NaN();t.timeline.rateScale=0;
    const auto oldRuntime=t;const auto oldCore=c;
    require(mc::setMacModTremoloClockSync(1.f,c,t,nullptr)&&same(t,oldRuntime)&&same(c,oldCore),
        "duplicate sync read/validated/copied unrelated state");
    require(!mc::setMacModTremoloClockSync(0.f,c,t,nullptr)&&same(t,oldRuntime)&&same(c,oldCore),
        "changed invalid sync committed state");
    prepare(c,t);t.clock.sampleRate=96000.f;c.depthTiming.sampleRate=1234.f;c.voice.slew.sampleRate=48000.f;
    require(mc::setMacModTremoloClockHertz(6000.f,c,t)&&c.voice.increment==.0625f&&c.frequency==6000.f,
        "clock Hertz used gain Fs instead of separate clock Fs");
    for(float bad:{-1.f,21.f,std::numeric_limits<float>::quiet_NaN()}){
        const auto rt=t;const auto core=c;
        require(!mc::setMacModTremoloClockNote(bad,c,t)&&same(rt,t)&&same(core,c),"invalid private note committed state");
    }
}
void routing(){
    auto s=std::make_unique<mod::ModMonoState>();auto chorus=std::make_unique<mc::MacModChorusRuntimeState>();Runtime t;
    auto reset=[&](float mode){
        require(mod::prepareModMonoMac(48000.f,{.5f,.5f,mode,0.f,0.f},*s)
            &&mc::prepareMacModChorusSourceSelected(48000.f,.5f,.5f,0.f,0,*chorus)
            &&mc::prepareMacModTremoloClock48k(s->tremolo,t),"two-motor clock routing preparation");
    };
    for(unsigned note=0;note<14;++note){
        reset(0.f);s->publicParameters[3].dirty=1;s->publicParameters[3].target=float(note);
        Block b;b.fill(.125f);float level=1.f;
        require(mod::processModMonoMacClockedBlock32(b.data(),*s,*chorus,nullptr,level,t),"public note fanout process failed");
        require(s->tremoloParameters[2].target==float(note+7)&&s->chorusParameters[2].target==float(note+7)
            &&t.clock.periodTicks==mac_clock_golden::rates[note+7].period
            &&chorus->voice.clock.periodTicks==t.clock.periodTicks&&t.timeline.offsetFrames==32
            &&chorus->voice.timeline.offsetFrames==0,"public +7 fanout or active/dormant timeline order differs");
    }
    reset(1.f);const auto oldPhase=s->tremolo.voice.phase;
    mod::setModMonoParameter(mod::ModMonoParameter::sync,1.f,*s);
    mod::setModMonoParameter(mod::ModMonoParameter::note,0.f,*s);
    mod::ModSourceClock source;source.quarterTicks=6000;source.resync=1;Block b;b.fill(.125f);float level=1.f;
    require(mod::processModMonoMacClockedBlock32(b.data(),*s,*chorus,&source,level,t),"dormant T sync/note fanout failed");
    require(t.clock.synced==1&&chorus->voice.clock.synced==1&&t.clock.periodTicks==12000
        &&chorus->voice.clock.periodTicks==12000&&t.timeline.offsetFrames==0
        &&s->tremolo.voice.phase==oldPhase&&chorus->voice.timeline.offsetFrames==32,
        "dormant T clock advanced or public sync/note skipped a child");
    reset(0.f);const auto c0=chorus->voice.timeline;mod::setModMonoParameter(mod::ModMonoParameter::note,0.f,*s);
    b.fill(.125f);
    require(!mod::processModMonoMacClockedBlock32(b.data(),*s,*chorus,nullptr,level)&&same(c0,chorus->voice.timeline),
        "supplied-Core API silently discarded sync/note without an owner");
}
NativeSignalParameters parameters(){
    NativeSignalParameters p;p.modulationProfile=NativeModulationProfile::macArm64;p.macTremoloClock=true;
    p.ampEnabled=false;p.cabinetEnabled=false;p.gateEnabled=false;p.postEffectsEnabled=false;
    p.equalizer.bypassed=true;p.modulation={.5f,.5f,0.f,0.f,0.f};
    p.metronome.active=false;p.metronomeTransportPlaying=false;return p;
}
bool silent(const Block& b){return std::all_of(b.begin(),b.end(),[](float v){return v==0.f;});}
void nativeTransport(){
    auto p=parameters();auto path=std::make_unique<NativeSignalPath>();path->prepare(48000.f,p);
    for(unsigned ch=0;ch<2;++ch){
        auto& core=NativeModulationContextTestAccess::state(*path,ch).tremolo;
        auto& t=NativeModulationContextTestAccess::clock(*path,ch);
        require(mc::setMacModTremoloClockHertz(375.f,core,t),"native test selected free-frequency setup");
    }
    mod::ModSourceClock source;source.resync=1;source.seconds=.5;source.quarterTicks=12000;
    Block l;l.fill(.125f);auto r=l;const auto original=source;
    require(path->processStereoBlock32(l.data(),r.data(),source)&&same(source,original),"Native T context failed or mutated shared frame");
    for(unsigned ch=0;ch<2;++ch){
        const auto& core=NativeModulationContextTestAccess::state(*path,ch).tremolo;
        const auto& t=NativeModulationContextTestAccess::clock(*path,ch);
        require(core.voice.phase==.75f&&t.clock.phase==.75f&&core.voice.increment==.0078125f
            &&t.timeline.offsetFrames==32,"Native context did not precede32 samples or projected stereo state differs");
    }
    p.modulationSync=1.f;p.modulationNote=0.f;path->setParameters(p);source.resync=0;
    l.fill(.125f);r=l;
    require(path->processStereoBlock32(l.data(),r.data(),source),"Native public2/3 snapshot rejected");
    for(unsigned ch=0;ch<2;++ch){
        const auto& s=NativeModulationContextTestAccess::state(*path,ch);const auto& t=NativeModulationContextTestAccess::clock(*path,ch);
        require(t.clock.synced==1&&t.clock.periodTicks==12000&&s.publicParameters[3].target==0.f
            &&s.tremoloParameters[2].target==7.f,"Native snapshot did not reach T private sync/note");
    }
    auto& bad=NativeModulationContextTestAccess::clock(*path,1);bad.timeline.rateScale=0;source.resync=1;
    l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data(),source)&&silent(l)&&silent(r)
        &&!NativeModulationContextTestAccess::valid(*path),"right T clock rejection did not silence stereo/latch");
    bad.timeline.rateScale=172800000;source.resync=0;l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data(),source)&&silent(l)&&silent(r),"field repair bypassed clock latch");
    path->prepare(48000.f,p);l.fill(.125f);r=l;
    require(path->processStereoBlock32(l.data(),r.data(),source),"fresh prepare did not restore clock owner");
    const auto counter=NativeModulationContextTestAccess::clock(*path,0).timeline.offsetFrames;
    path->setParameters(p);require(NativeModulationContextTestAccess::clock(*path,0).timeline.offsetFrames==counter,
        "unchanged snapshot restarted clock lifecycle");
    bool ok=true;for(unsigned i=0;i<8;++i){l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data(),source)&&ok;}
    const auto a=allocations,b=deallocations;const auto caller=fpcr();tracking=true;
    for(unsigned i=0;i<32;++i){
        p.modulationNote=float(i%14);p.modulationSync=float(i%2);path->setParameters(p);
        l.fill(.125f);r=l;ok=path->processStereoBlock32(l.data(),r.data(),source)&&fpcr()==caller&&ok;
    }
    tracking=false;require(ok&&allocations==a&&deallocations==b,"warm clock snapshot/audio allocated/rejected/changed FPCR");
    p.modulationNote=14.f;path->setParameters(p);l.fill(.125f);r=l;
    require(!path->processStereoBlock32(l.data(),r.data())&&silent(l)&&silent(r),"invalid native note was silently accepted");
    p.modulationNote=6.f;path->prepare(48000.f,p);l.fill(.125f);r=l;
    require(path->processStereoBlock32(l.data(),r.data(),source)
        &&NativeModulationContextTestAccess::clock(*path,0).timeline.offsetFrames!=0,
        "owner-toggle fixture did not first advance its clock");
    p.macTremoloClock=false;path->setParameters(p);
    require(NativeModulationContextTestAccess::clock(*path,0).timeline.offsetFrames==0,
        "owner selection toggle did not perform fresh prepare");
}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void* p)noexcept{release(p);}void operator delete[](void* p)noexcept{release(p);}
void operator delete(void* p,std::size_t)noexcept{release(p);}void operator delete[](void* p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void* p,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::align_val_t)noexcept{release(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{release(p);}
int main(){try{
    CallerFpcr mode(0);frozenEventGraphs();phaseOrderAndGuards();routing();nativeTransport();require(fpcr()==0,"caller FPCR changed");
    std::printf("{\"passed\":true,\"checks\":%u,\"rate_rows\":25,\"free_phase_rows\":4,\"context_rows\":24,\"public_notes\":14,\"rt_blocks\":32,\"cxx_new\":%zu,\"cxx_delete\":%zu,\"native_admission\":false}\n",checks,allocations,deallocations);
    return 0;
}catch(const std::exception& e){tracking=false;std::fprintf(stderr,"MacTremoloClock OWN FAIL: %s\n",e.what());return 1;}}
