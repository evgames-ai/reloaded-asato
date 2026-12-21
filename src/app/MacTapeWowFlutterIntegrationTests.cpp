// Private composition tests. The expected T11 computation calls the accepted
// supplied-value leaf; it is a binding reference, NOT an independent oracle.
#include "NativeAudioAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeWowFlutter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace wow_binding_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){wow_binding_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){wow_binding_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new(n);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return ::operator new[](n);}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new(n,a);}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return ::operator new[](n,a);}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{wow_binding_alloc::deletes.fetch_add(1);std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,const std::nothrow_t&)noexcept{::operator delete(p);}
void operator delete[](void* p,const std::nothrow_t&)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t a,const std::nothrow_t&)noexcept{::operator delete(p,a);}
void operator delete[](void* p,std::align_val_t a,const std::nothrow_t&)noexcept{::operator delete(p,a);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& core(RecoveredTapeDelay& p){return p.object.dsp.core;}
    static auto& arena(RecoveredTapeDelay& p){return p.arena;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p,unsigned c){return p.fromInternal[c];}
    static auto queued(const NativeAudioAdapter& p){return p.queued;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static void quantum(NativeAudioAdapter& p){for(auto& a:p.internal)a.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace d=reloaded::dsp;
namespace t=d::timefx::tape;
namespace m=t::mac;
namespace wf=m::wowflutter;
using Block=std::array<float,32>;
using Profile=t::TapeProcessingProfile;
using Access=t::MacTapeIntegrationTestAccess;
using Native=d::NativeMacTapeIntegrationTestAccess;
unsigned checks=0;
void check(bool ok,const char* message){++checks;if(!ok)throw std::runtime_error(message);}
float value(std::uint32_t bits){float x;std::memcpy(&x,&bits,4);return x;}
std::uint32_t word(const float& x){std::uint32_t bits;std::memcpy(&bits,&x,4);return bits;}
void bits(float& to,const float& from){std::memcpy(&to,&from,4);}
template<class T>auto image(const T& x){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> a;std::memcpy(a.data(),&x,sizeof(T));return a;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0\nisb"::"r"(x):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t x){fpcr(x);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F f){
    const auto n=wow_binding_alloc::news.load();const auto del=wow_binding_alloc::deletes.load();const auto env=fpcr();
    const bool ok=f();
    check(n==wow_binding_alloc::news.load()&&del==wow_binding_alloc::deletes.load(),"controlled C++ new/delete changed");
    check(env==fpcr(),"binding changed inherited FPCR");return ok;
}
template<class T>struct Box {
    std::array<std::uint32_t,4> before{{0x13579bdfu,0x13579bdfu,0x13579bdfu,0x13579bdfu}};
    T object{};
    std::array<std::uint32_t,4> after{{0x2468ace0u,0x2468ace0u,0x2468ace0u,0x2468ace0u}};
};
template<class T>void canaries(const Box<T>& b){for(auto v:b.before)check(v==0x13579bdfu,"prefix canary changed");for(auto v:b.after)check(v==0x2468ace0u,"suffix canary changed");}
Block audio(unsigned block){Block a{};for(unsigned i=0;i<32;++i)a[i]=float(int((i*7+block*3)%31)-15)*0x1p-9f;return a;}
void prepare(t::TapeProcessingContext& c){check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,c),"Mac metadata prepare rejected");}
void fixture(t::TapeWowFlutterState& s,std::uint32_t size=349){
    // Supplied OWN fields, not a constructor/default/rate/table identity claim.
    s={};s.parameterPrefix.fill(0x51);s.ringSize=size;s.writeIndex=size-3;s.ring=s.ringStorage.data();
    for(unsigned i=0;i<s.ringStorage.size();++i)s.ringStorage[i]=float(int(i%37)-18)*0x1p-11f;
    auto& x=s.model;x.sampleRate=value(0x7fc11111u);x.shape=value(0xff800000u);x.parameterData.fill(0x6a);
    x.wowLevel=.625f;x.wowGain=.75f;x.flutterDepth=.03125f;x.phaseIncrement=5.f;
    x.wowPhase=138.f;x.flutterPhase=139.f;x.wowTableIndex=2;x.flutterTableIndex=4;x.wowPointIndex=2;
    x.wowPoints={{.03125f,-.0625f,.09375f,-.125f}};
    x.wowTable=t::recoveredWowTable().data();x.flutterTable=t::recoveredFlutterTable().data();
    x.wowTableSize=17;x.flutterTableSize=19;x.wowTablePadding=-73;x.flutterTableSizeCopy=-91;
    const std::array<std::array<float,5>,3> coefficients{{
        {{.5f,.125f,-.0625f,-.125f,.03125f}},
        {{.75f,-.0625f,.03125f,.0625f,-.03125f}},
        {{1.125f,.03125f,-.015625f,-.03125f,.015625f}}
    }};
    for(unsigned k=0;k<3;++k){auto& f=x.filters[k];f.coefficients=coefficients[k];
        f.history={{.015625f*float(k+1),-.0078125f*float(k+1),value(0x7fc22220u+k),value(0xff800000u)}};
        f.sampleRate=value(0x7fc33330u+k);f.frequency=value(0x7f800000u);f.q=value(0xff800000u);
        f.gain=value(0x7fc44440u+k);f.type=0xfedcba00u+k;f.scale=value(0x7fc55550u+k);
    }
}
void copyState(const t::TapeWowFlutterState& from,t::TapeWowFlutterState& to){
    std::memcpy(&to,&from,sizeof(to));to.ring=to.ringStorage.data(); // Explicit TEST setup only.
}
wf::ReadSpan table(const float* p){
    const auto& a=t::recoveredWowTable();const auto& b=t::recoveredFlutterTable();
    if(p==a.data())return {a.data(),a.size()};if(p==b.data())return {b.data(),b.size()};return {nullptr,0};
}
void selected(t::TapeModulationModel& to,const t::TapeModulationModel& from){
    bits(to.wowPhase,from.wowPhase);bits(to.flutterPhase,from.flutterPhase);
    to.wowTableIndex=from.wowTableIndex;to.flutterTableIndex=from.flutterTableIndex;to.wowPointIndex=from.wowPointIndex;
    for(unsigned j=0;j<4;++j)bits(to.wowPoints[j],from.wowPoints[j]);
    for(unsigned k=0;k<3;++k){bits(to.filters[k].history[0],from.filters[k].history[0]);bits(to.filters[k].history[1],from.filters[k].history[1]);}
}
void preserved(const t::TapeWowFlutterState& after,const t::TapeWowFlutterState& before){
    t::TapeModulationModel normalized;std::memcpy(&normalized,&after.model,sizeof(normalized));selected(normalized,before.model);
    check(image(normalized)==image(before.model),"unselected metadata/coefficients/history2..3/descriptors changed");
    check(after.parameterPrefix==before.parameterPrefix&&after.ringSize==before.ringSize&&after.ring==before.ring,"owner prefix or ring descriptors changed");
}
void same(const t::TapeWowFlutterState& a,const t::TapeWowFlutterState& b){
    check(image(a.model)==image(b.model)&&image(a.ringStorage)==image(b.ringStorage)&&a.writeIndex==b.writeIndex,"binding differs from qualified-leaf composition");
    check(a.parameterPrefix==b.parameterPrefix&&a.ringSize==b.ringSize,"owner fields differ");
}
// This intentionally bypasses adapter guards: physical spans come from these
// explicit OWN objects. No copied-owner processing/rebind is hidden in audio.
bool reference(Block& a,t::TapeWowFlutterState& s,wf::Result* observed=nullptr){
    const auto& x=s.model;wf::Inputs in{};in.wowTable=table(x.wowTable);in.flutterTable=table(x.flutterTable);
    in.initialRing={s.ringStorage.data(),s.ringStorage.size()};in.audio=a;
    in.state.wow.phase=x.wowPhase;in.state.wow.tableIndex=x.wowTableIndex;in.state.wow.pointIndex=x.wowPointIndex;in.state.wow.points=x.wowPoints;
    for(unsigned k=0;k<3;++k){bits(in.state.wow.histories[k].z1,x.filters[k].history[0]);bits(in.state.wow.histories[k].z2,x.filters[k].history[1]);in.parameters.coefficients[k]=x.filters[k].coefficients;}
    bits(in.state.flutter.phase,x.flutterPhase);
    check(x.flutterTableIndex<=static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()),"reference fixture index not representable");
    in.state.flutter.tableIndex=static_cast<std::int32_t>(x.flutterTableIndex);
    in.parameters.wowLevel=x.wowLevel;in.parameters.wowGain=x.wowGain;in.parameters.sharedIncrement=x.phaseIncrement;in.parameters.flutterDepth=x.flutterDepth;
    in.wowLength=x.wowTableSize;in.flutterLength=x.flutterTableSize;in.ringSize=s.ringSize;in.writeIndex=s.writeIndex;
    wf::Result r{};if(!wf::process32(in,r))return false;
    check(r.writeIndex<s.ringSize&&r.state.flutter.tableIndex>=0,"qualified result cursor invalid");
    for(const auto& w:r.writes)check(w.index<s.ringSize&&w.index<s.ringStorage.size(),"qualified journal invalid");
    if(observed)std::memcpy(observed,&r,sizeof(r));
    for(const auto& w:r.writes)bits(s.ringStorage[w.index],w.value);
    bits(s.model.wowPhase,r.state.wow.phase);s.model.wowTableIndex=r.state.wow.tableIndex;s.model.wowPointIndex=r.state.wow.pointIndex;s.model.wowPoints=r.state.wow.points;
    for(unsigned k=0;k<3;++k){bits(s.model.filters[k].history[0],r.state.wow.histories[k].z1);bits(s.model.filters[k].history[1],r.state.wow.histories[k].z2);}
    bits(s.model.flutterPhase,r.state.flutter.phase);s.model.flutterTableIndex=static_cast<std::uint32_t>(r.state.flutter.tableIndex);
    a=r.audio;s.writeIndex=r.writeIndex;return true;
}
void suppliedAndContinuity(){
    for(auto size:{std::uint32_t{7},std::uint32_t{349},std::uint32_t{768}}){
        Box<t::TapeWowFlutterState> actual;fixture(actual.object,size);t::TapeWowFlutterState expected{};copyState(actual.object,expected);
        t::TapeProcessingContext c;prepare(c);
        for(unsigned block=0;block<2;++block){
            Box<Block> a;a.object=audio(block);auto wanted=a.object;const auto before=actual.object;wf::Result result{};
            check(call([&]{return reference(wanted,expected,&result);}),"qualified reference rejected supplied fields");
            check(call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),actual.object,c);}),"real binding rejected supplied fields");
            check(image(a.object)==image(wanted),"binding selected wrong mono input");same(actual.object,expected);preserved(actual.object,before);
            std::array<bool,t::tapeModulationRingSize> touched{};for(const auto& w:result.writes)touched[w.index]=true;
            unsigned count=0;for(unsigned j=0;j<touched.size();++j){if(touched[j])++count;else check(word(actual.object.ringStorage[j])==word(before.ringStorage[j]),"unjournaled ring cell changed");}
            if(size==7)check(count<32,"small-ring repeated-write witness disappeared");
            canaries(a);canaries(actual);
        }
    }
}
void maskedWow(){
    Box<t::TapeWowFlutterState> actual;fixture(actual.object);auto& x=actual.object.model;
    x.phaseIncrement=0.f;x.wowPhase=0.f;x.wowTable=nullptr;x.wowTableSize=std::numeric_limits<std::int32_t>::min();x.wowTableIndex=std::numeric_limits<std::int32_t>::min();x.flutterDepth=0.f;
    for(auto& f:x.filters){f.coefficients.fill(value(0x7fc66666u));f.history[0]=value(0x7fc77777u);f.history[1]=value(0xff800000u);}
    const auto before=actual.object;t::TapeWowFlutterState expected{};copyState(actual.object,expected);
    Box<Block> a;a.object=audio(3);auto wanted=a.object;t::TapeProcessingContext c;prepare(c);
    check(call([&]{return reference(wanted,expected);}),"masked qualified reference rejected");
    check(call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),actual.object,c);}),"adapter eagerly validated dormant wow");
    check(image(a.object)==image(wanted),"masked output differs");same(actual.object,expected);preserved(actual.object,before);
    check(actual.object.model.wowTable==nullptr&&actual.object.model.wowTableIndex==before.model.wowTableIndex,"dormant wow descriptor normalized");
    for(unsigned k=0;k<3;++k)check(image(actual.object.model.filters[k])==image(before.model.filters[k]),"masked filter was inspected/published");
    canaries(actual);canaries(a);
}
enum class Bad {foreignRing,zeroRing,largeRing,cursor,wideFlutter,flutterUnavailable,flutterLength,lateWow,filter0,filter1,filter2,lateAudio,aliasAudio,nullAudio};
void refusalsAndEpoch(){
    for(auto bad:{Bad::foreignRing,Bad::zeroRing,Bad::largeRing,Bad::cursor,Bad::wideFlutter,Bad::flutterUnavailable,Bad::flutterLength,Bad::lateWow,Bad::filter0,Bad::filter1,Bad::filter2,Bad::lateAudio,Bad::aliasAudio,Bad::nullAudio}){
        Box<t::TapeWowFlutterState> state;fixture(state.object);Box<Block> a;a.object=audio(4);auto& s=state.object;auto& x=s.model;
        switch(bad){
        case Bad::foreignRing:s.ring=s.ringStorage.data()+1;break;
        case Bad::zeroRing:s.ringSize=0;break;
        case Bad::largeRing:s.ringSize=t::tapeModulationRingSize+1;break;
        case Bad::cursor:s.writeIndex=s.ringSize;break;
        case Bad::wideFlutter:x.flutterTableIndex=0x80000000u;break;
        case Bad::flutterUnavailable:x.flutterDepth=0.f;x.flutterTable=s.ringStorage.data();break;
        case Bad::flutterLength:x.flutterTableSize=static_cast<std::int32_t>(t::tapeModulationTableSize+1);break;
        case Bad::lateWow:x.wowPhase=113.f;x.phaseIncrement=1.f;x.wowTable=nullptr;break;
        case Bad::filter0:case Bad::filter1:case Bad::filter2:{const auto k=static_cast<unsigned>(bad)-static_cast<unsigned>(Bad::filter0);x.wowPhase=144.f;x.phaseIncrement=1.f;x.filters[k].coefficients[2]=value(0x7fc88888u);break;}
        case Bad::lateAudio:a.object[31]=value(0x7fc99999u);break;
        default:break;
        }
        const auto before=image(s);const auto audioBefore=image(a);t::TapeProcessingContext c;prepare(c);
        float* pointer=bad==Bad::nullAudio?nullptr:(bad==Bad::aliasAudio?s.model.wowPoints.data():a.object.data());
        check(!call([&]{return t::processTapeMacWowFlutterBlock32(pointer,s,c);}),"invalid binding unexpectedly accepted");
        check(c.requiresPrepare&&!c.valid,"binding false did not latch context");
        check(image(s)==before&&image(a)==audioBefore,"false changed entry state/audio");
        // Repair only this test fixture. Repair alone must not clear the epoch.
        fixture(s);const auto repaired=image(s);
        check(!call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),s,c);}),"repair cleared rejected epoch");
        check(image(s)==repaired&&image(a)==audioBefore,"latched binding advanced");
        prepare(c);a.object=audio(5);
        check(call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),s,c);}),"declared metadata prepare failed after fixture repair");
        canaries(a);canaries(state);
    }
    Box<t::TapeWowFlutterState> s;fixture(s.object);auto copied=s.object;const auto original=image(s.object);Box<Block> a;a.object=audio(0);
    t::TapeProcessingContext c;prepare(c);const auto copyBefore=image(copied);
    check(!call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),copied,c);}),"copied ring pointer was silently rebound");
    check(image(copied)==copyBefore&&image(s.object)==original,"unbound copy touched an owner");
    check(t::prepareTapeProcessing(Profile::windowsPe,48000.f,c),"PE metadata prepare failed");
    check(!call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),s.object,c);})&&c.requiresPrepare,"Mac helper fell back on PE context");
    prepare(c);const auto frozen=image(s.object);const auto input=image(a);
    {FpScope unsupported(std::uint64_t{1}<<22);check(!call([&]{return t::processTapeMacWowFlutterBlock32(a.object.data(),s.object,c);}),"unsupported FP context accepted");}
    check(image(s.object)==frozen&&image(a)==input&&c.requiresPrepare,"unsupported FP refusal changed numerical entry");
}
t::TapeDelaySettings settings(){t::TapeDelaySettings s;s.active=true;s.syncMode=0;s.timeMilliseconds=32.f;return s;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.tapeProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}
std::uint64_t ringHash(const t::TapeRingDescriptor& ring){
    std::uint64_t h=1469598103934665603ull;for(std::int32_t i=0;i<ring.size;++i){h^=word(ring.samples[i]);h*=1099511628211ull;}return h;
}
void prefix(Block& mono,const Block& l,const Block& r,t::TapeCoreState& expected,t::TapeProcessingContext& c){
    check(m::downmixBlock32({mono.data(),32},{l.data(),32},{r.data(),32}),"qualified downmix rejected");
    check(m::binding::processSourceGain32(expected.feedback.data(),expected.feedbackGain,c),"qualified feedback gain rejected");
    for(unsigned i=0;i<32;++i)mono[i]=mono[i]+expected.feedback[i];
    check(t::processTapeMacGateBlock32(mono.data(),expected.gate,c),"qualified gate rejected");
}
void realCorePrefixes(){
    for(bool laterSaturationStop:{false,true}){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();check(owner->prepare(48000,settings(),Profile::experimentalMacPrimitives),"core fixture prepare failed");
        auto& s=Access::core(*owner);auto& arena=Access::arena(*owner);fixture(s.modulation);s.modulation.model.wowLevel=0.f;s.modulation.model.flutterDepth=0.f;
        s.feedback.fill(.03125f);s.feedbackGain.current=.5f;s.feedbackGain.target=1.f;s.feedbackGain.remaining=96.f;s.gate={0,0,0,0,0,0,1,0};
        if(laterSaturationStop){s.saturation.dirty=0;s.saturation.startupBlocks=15;s.saturation.smoothing=value(0x7fcaaaabu);}
        else{s.modulation.model.wowPhase=113.f;s.modulation.model.phaseIncrement=1.f;s.modulation.model.wowTable=nullptr;}
        Box<Block> l;l.object=audio(1);Box<Block> r;r.object=audio(7);const auto lBefore=image(l);const auto rBefore=image(r);
        const auto arenaBefore=image(arena);const auto ringBefore=ringHash(s.ring);auto expected=s;
        std::array<std::array<unsigned char,sizeof(t::TapeFractionalReader)>,4> readerBefore{};for(unsigned h=0;h<4;++h)readerBefore[h]=image(*s.readers[h]);
        t::TapeProcessingContext ref;prepare(ref);Block mono{};prefix(mono,l.object,r.object,expected,ref);
        if(laterSaturationStop){
            auto wrong=expected.modulation;auto leftOnly=l.object;
            check(call([&]{return reference(leftOnly,wrong);}),"fixed wrong-input witness rejected");
            check(call([&]{return reference(mono,expected.modulation);}),"T11 prefix reference rejected");
            check(image(wrong.ringStorage)!=image(expected.modulation.ringStorage),"fixture cannot discriminate core mono from raw left input");
        }
        t::TapeProcessingContext c;prepare(c);
        check(!call([&]{return t::processTapeCoreBlock32(l.object.data(),r.object.data(),s,arena,c);}),"expected test STOP was not propagated");
        check(c.requiresPrepare&&!c.valid,"core lost T11/later rejection");
        check(image(s)==image(expected),"core prefix/state differs at T11 boundary");
        check(image(arena)==arenaBefore&&ringHash(s.ring)==ringBefore,"T11 failure/later STOP reached arena/primary ring");
        for(unsigned h=0;h<4;++h)check(image(*s.readers[h])==readerBefore[h],"failure reached a head reader");
        check(image(l)==lBefore&&image(r)==rBefore,"failed core published its local mono");
        const auto stopped=image(s);
        check(!call([&]{return t::processTapeCoreBlock32(l.object.data(),r.object.data(),s,arena,c);}),"latched core ran a second prefix");
        check(image(s)==stopped,"latched core advanced after false");canaries(l);canaries(r);
    }
}
void nativeAndAdapterEpoch(){
    const auto p=parameters();
    auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000,p);Block l{},r{};
    check(call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native baseline rejected");
    auto& owner=Native::owner(*path);auto& mod=Access::core(owner).modulation;
    const auto saved=mod.model.flutterTableIndex;mod.model.flutterTableIndex=0x80000000u;const auto frozen=image(mod);const auto arena=image(Access::arena(owner));
    check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native swallowed T11 false");
    check(path->tapeRequiresExplicitPrepare()&&image(mod)==frozen&&image(Access::arena(owner))==arena,"Native changed failed T11/later numerical state");
    path->setParameters(p);path->recoverFromNonFinite();
    check(path->tapeRequiresExplicitPrepare()&&image(mod)==frozen,"snapshot/NaN recovery cleared T11 epoch");
    mod.model.flutterTableIndex=saved;const auto repaired=image(mod);
    check(!call([&]{return path->processStereoBlock32(l.data(),r.data());})&&image(mod)==repaired,"poison repair advanced/cleared rejected Native epoch");
    path->prepare(48000,p);
    check(!path->tapeRequiresExplicitPrepare()&&call([&]{return path->processStereoBlock32(l.data(),r.data());}),"explicit warm Native prepare failed after test-poison repair");
    auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter prepare rejected");
    check(call([&]{Native::quantum(*adapter);return !Native::rejected(*adapter);}),"Adapter baseline rejected");
    auto& ap=Native::path(*adapter);auto& am=Access::core(Native::owner(ap)).modulation;
    const auto oldIndex=am.model.flutterTableIndex;am.model.flutterTableIndex=0x80000000u;const auto stopped=image(am);
    const auto from0=image(Native::from(*adapter,0));const auto from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
    call([&]{Native::quantum(*adapter);return true;});
    check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&ap.tapeRequiresExplicitPrepare(),"Adapter lost T11 rejection epoch");
    check(image(am)==stopped&&image(Native::from(*adapter,0))==from0&&image(Native::from(*adapter,1))==from1&&Native::queued(*adapter)==queued,"failed quantum advanced T11/resamplers/FIFO");
    adapter->setParameters(p);check(Native::rejected(*adapter)&&ap.tapeRequiresExplicitPrepare(),"Adapter snapshot cleared rejection");
    am.model.flutterTableIndex=oldIndex;check(ap.tapeRequiresExplicitPrepare(),"test repair cleared Adapter epoch");
    check(adapter->prepare(48000,p)&&!ap.tapeRequiresExplicitPrepare(),"explicit warm Adapter prepare failed after test-poison repair");
    check(call([&]{Native::quantum(*adapter);return !Native::rejected(*adapter);}),"repaired Adapter did not resume");
}
void preservedPE(){
    check(d::NativeSignalParameters{}.tapeProcessingProfile==Profile::windowsPe,"default profile changed");
    auto a=std::make_unique<t::RecoveredTapeDelay>();auto b=std::make_unique<t::RecoveredTapeDelay>();
    check(a->prepare(48000,settings())&&b->prepare(48000,settings(),Profile::windowsPe),"PE prepare changed");
    for(unsigned pass=0;pass<2;++pass){auto l=audio(pass);auto r=audio(pass+1);auto el=l;auto er=r;a->processBlock32(l.data(),r.data());check(b->processBlock32Checked(el.data(),er.data()),"explicit PE checked route rejected");check(image(l)==image(el)&&image(r)==image(er),"legacy/checked PE outputs differ");same(Access::core(*a).modulation,Access::core(*b).modulation);}
}
}
int main(){
    try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);suppliedAndContinuity();maskedWow();refusalsAndEpoch();realCorePrefixes();nativeAndAdapterEpoch();preservedPE();}
        std::printf("%u wow/flutter supplied-field/composition/prefix/epoch checks; qualified-leaf reference, no independent numeric oracle\n",checks);return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
