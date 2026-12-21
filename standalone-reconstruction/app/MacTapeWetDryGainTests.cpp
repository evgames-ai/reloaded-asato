// Written-only: supplied-state bindings and dispatch, no new numeric oracle.
#include "NativeAudioAdapter.hpp"
#include "amps/mac/RecoveredMacMonoGain.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace wetdry_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){wetdry_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){wetdry_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{wetdry_alloc::deletes.fetch_add(1);std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::align_val_t)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{::operator delete(p);}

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
    static std::size_t queued(const NativeAudioAdapter& p){return p.queued;}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static void quantum(NativeAudioAdapter& p){for(auto& c:p.internal)c.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}

namespace {
namespace d=reloaded::dsp;namespace t=d::timefx::tape;namespace b=t::mac::binding;
using Profile=t::TapeProcessingProfile;using Block=std::array<float,32>;
using Access=t::MacTapeIntegrationTestAccess;using Native=d::NativeMacTapeIntegrationTestAccess;
unsigned checks=0;
void check(bool condition,const char* text){++checks;if(!condition)throw std::runtime_error(text);}
float value(std::uint32_t bits){float x;std::memcpy(&x,&bits,4);return x;}
std::uint32_t word(float x){std::uint32_t bits;std::memcpy(&bits,&x,4);return bits;}
template<class T>auto image(const T& x){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> out;std::memcpy(out.data(),&x,sizeof(T));return out;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0\nisb"::"r"(x):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t x){fpcr(x);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F function){const auto n=wetdry_alloc::news.load(),del=wetdry_alloc::deletes.load(),env=fpcr();const bool result=function();check(n==wetdry_alloc::news.load()&&del==wetdry_alloc::deletes.load(),"view/body allocated or deleted C++ storage");check(fpcr()==env,"view/body changed FPCR");return result;}
t::TapeProcessingContext context(){t::TapeProcessingContext c;check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,c),"Mac context preparation failed");return c;}
struct GuardedBlock {std::array<std::uint32_t,8> before;Block audio;std::array<std::uint32_t,8> after;};
static_assert(sizeof(GuardedBlock)==192);
GuardedBlock block(){GuardedBlock g;g.before.fill(0x13579bdfu);g.after.fill(0x2468ace0u);g.audio.fill(1.f);return g;}
void canaries(const GuardedBlock& g){for(auto x:g.before)check(x==0x13579bdfu,"prefix canary changed");for(auto x:g.after)check(x==0x2468ace0u,"suffix canary changed");}
t::SourceGain20 gain(float current,float target,float remaining){t::SourceGain20 s;s.sampleRate=value(0x7fc01337u);s.milliseconds=value(0xff800000u);s.current=current;s.target=target;s.remaining=remaining;return s;}
void preserved(const t::SourceGain20& s,const t::SourceGain20& before){check(word(s.sampleRate)==word(before.sampleRate)&&word(s.milliseconds)==word(before.milliseconds)&&word(s.target)==word(before.target),"view touched timing or supplied target bits");}

// Exact dyadic expectations copied semantically from the accepted Comp Gain
// DYADIC_EXPECTATIONS_BEFORE_IMPLEMENTATION.json; no new generated goldens.
void independentRamp64(){
    auto g=block();auto s=gain(value(0x3f800000u),value(0x3f800081u),value(0x43800000u));const auto before=s;auto c=context();
    for(unsigned pass=0;pass<2;++pass){g.audio.fill(1.f);check(call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"dyadic gain view rejected");
        const std::uint32_t start=pass?0x3f800010u:0x3f800000u;
        for(unsigned i=0;i<32;++i)check(word(g.audio[i])==start+i,"Mac31-FMA dyadic ramp differs");
        check(word(s.current)==(pass?0x3f800020u:0x3f800010u),"stored endpoint confused with gain31");
        check(word(s.remaining)==(pass?0x43400000u:0x43600000u),"view countdown differs");preserved(s,before);canaries(g);
    }
    check(c.valid&&!c.requiresPrepare,"valid ramp rejected its context");
}
void qualifiedViews(){
    struct Case {float current,target,remaining;};
    const std::array<Case,8> cases{{{0.f,1.f,64.f},{1.f,0.f,32.f},{1.f,-1.f,96.f},{-.25f,.75f,16.f},
        {0.f,value(0x3727c5acu),256.f},{0.f,value(0x3727c5adu),256.f},{1.f,-.5f,0.f},{1.f,.5f,-32.f}}};
    for(const auto& v:cases){auto g=block();for(unsigned i=0;i<32;++i)g.audio[i]=float(int(i%9)-4)*.125f;auto expected=g.audio;auto s=gain(v.current,v.target,v.remaining);const auto before=s;d::GainState e{v.current,v.target,v.remaining};
        d::amps::mac::processMonoGainBlock32(expected.data(),e);auto c=context();
        check(call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"supplied finite view rejected");check(image(g.audio)==image(expected)&&word(s.current)==word(e.current)&&word(s.remaining)==word(e.remainingSamples),"view is not the qualified Mac leaf");preserved(s,before);canaries(g);
    }
}
void snapAndSignedZero(){
    for(float remaining:{0.f,value(0x80000000u),-32.f}){auto g=block();for(unsigned i=0;i<32;++i)g.audio[i]=(i&1)?-1.f:1.f;auto s=gain(1.f,value(0x80000000u),remaining);const auto before=s;auto c=context();
        check(call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"signed-zero snap rejected");
        for(unsigned i=0;i<32;++i)check(word(g.audio[i])==((i&1)?0u:0x80000000u),"signed-zero product changed");
        check(word(s.current)==0x80000000u&&word(s.remaining)==0,"snap failed target -0/countdown +0");preserved(s,before);canaries(g);
    }
    auto g=block();auto s=gain(0.f,value(0x3727c5acu),256.f);auto c=context();check(b::processSourceGain32(g.audio.data(),s,c),"epsilon equality rejected");
    for(float x:g.audio)check(word(x)==0x3727c5acu,"epsilon equality did not snap");
}
void finiteSnapWithOverflowingComparison(){
    // This view does not promise every internal temporary is finite. With a
    // nonpositive countdown, finite endpoints with an overflowing difference
    // still snap normally if the consumed products and published state are finite.
    auto g=block();g.audio.fill(0.f);auto expected=g.audio;
    auto s=gain(std::numeric_limits<float>::max(),-std::numeric_limits<float>::max(),0.f);const auto before=s;
    d::GainState e{s.current,s.target,s.remaining};d::amps::mac::processMonoGainBlock32(expected.data(),e);auto c=context();
    check(call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"finite snap was over-restricted by an unconsumed ramp difference");
    check(image(g.audio)==image(expected)&&word(s.current)==word(e.current)&&word(s.remaining)==word(e.remainingSamples),"overflow-comparison snap differs from qualified leaf");preserved(s,before);canaries(g);
}
void rejectionCases(){
    const std::array<float,3> bad{{value(0x7fc43210u),value(0x7f800000u),value(0xff800000u)}};
    for(unsigned field=0;field<3;++field)for(float x:bad){auto g=block();auto s=gain(.5f,1.f,256.f);if(field==0)s.current=x;else if(field==1)s.target=x;else s.remaining=x;const auto gs=image(g);const auto ss=image(s);auto c=context();
        check(!call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"nonfinite used gain field accepted");check(image(g)==gs&&image(s)==ss&&!c.valid&&c.requiresPrepare,"field rejection published output/state or lost latch");}
    for(unsigned i=0;i<32;++i)for(float x:bad){auto g=block();g.audio[i]=x;auto s=gain(.5f,1.f,256.f);const auto gs=image(g);const auto ss=image(s);auto c=context();
        check(!call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"nonfinite input accepted");check(image(g)==gs&&image(s)==ss&&!c.valid&&c.requiresPrepare,"input rejection published state/audio or lost latch");}
    // First31 products are finite2; only sample31 overflows. Local publication
    // must still preserve the full block and SourceGain20.
    {auto g=block();g.audio[31]=std::numeric_limits<float>::max();auto s=gain(2.f,2.f,0.f);const auto gs=image(g);const auto ss=image(s);auto c=context();check(!call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"late product overflow accepted");check(image(g)==gs&&image(s)==ss&&c.requiresPrepare,"late product failure leaked local gain/audio");canaries(g);}
    // Finite input/state with an overflowing ramp endpoint.
    {auto g=block();auto s=gain(0.f,1.f,std::numeric_limits<float>::min());const auto gs=image(g);const auto ss=image(s);auto c=context();check(!call([&]{return b::processSourceGain32(g.audio.data(),s,c);}),"nonfinite endpoint accepted");check(image(g)==gs&&image(s)==ss&&c.requiresPrepare,"endpoint failure published owner/audio");}
    {auto g=block();auto s=gain(.5f,1.f,256.f);const auto ss=image(s);auto c=context();check(!b::processSourceGain32(nullptr,s,c)&&image(s)==ss&&c.requiresPrepare,"null audio was accepted");const auto gs=image(g);check(!b::processSourceGain32(g.audio.data(),s,c)&&image(g)==gs&&image(s)==ss,"latched view processed another block");}
    {auto g=block();auto s=gain(.5f,1.f,256.f);const auto gs=image(g);const auto ss=image(s);t::TapeProcessingContext c;check(!b::processSourceGain32(g.audio.data(),s,c)&&image(g)==gs&&image(s)==ss&&c.requiresPrepare,"PE context silently used Mac gain");}
    {auto g=block();auto s=gain(.5f,1.f,256.f);const auto gs=image(g);const auto ss=image(s);auto c=context();{FpScope unsupported(std::uint64_t{1}<<22);check(!b::processSourceGain32(g.audio.data(),s,c),"unsupported FP mode accepted");}check(image(g)==gs&&image(s)==ss&&c.requiresPrepare,"FP rejection modified owner/audio or lost latch");}
}

void suppliedBody(t::TapeSaturationState& s,t::TapeSaturationArena& a){
    t::resetTapeSaturation(s,a);a.values.fill(0.f);s.dirty=0;s.startupBlocks=15;s.drive=s.previousDrive=s.smoothing=0.f;s.dcTarget=s.dcCurrent=0.f;s.dcFilter={0.f,0.f,value(0x7fc09999u),1.f,0.f,0.f};
    s.wet=gain(1.f,value(0x3f800081u),256.f);s.dry=gain(1.f,value(0x3f800081u),256.f);s.follower.envelope=.125f;s.follower.last=.25f;
}
void wetDryStopOrder(){
    {t::TapeSaturationState s{};t::TapeSaturationArena a{};suppliedBody(s,a);s.wet.current=value(0x7fc12345u);const auto wet=image(s.wet);const auto dry=image(s.dry);const auto follower=image(s.follower);auto g=block();g.audio.fill(.001f);auto c=context();
        check(!call([&]{return t::processTapeMacSaturationBlock32(g.audio.data(),s,a,c);}),"wet false swallowed");check(image(s.wet)==wet&&image(s.dry)==dry&&image(s.follower)==follower&&c.requiresPrepare,"wet failure continued to dry/follower");for(float x:g.audio)check(x==0.f,"wet failure reached dry sum in zero-model fixture");canaries(g);}
    {t::TapeSaturationState s{};t::TapeSaturationArena a{};suppliedBody(s,a);s.dry.remaining=value(0x7fc54321u);const auto wetBefore=s.wet;const auto dry=image(s.dry);const auto follower=image(s.follower);auto g=block();g.audio.fill(.001f);auto c=context();
        check(!call([&]{return t::processTapeMacSaturationBlock32(g.audio.data(),s,a,c);}),"dry false swallowed");check(word(s.wet.current)==0x3f800010u&&word(s.wet.remaining)==0x43600000u,"dry failure did not occur after one wet update");preserved(s.wet,wetBefore);check(image(s.dry)==dry&&image(s.follower)==follower&&c.requiresPrepare,"dry failure published dry state or continued follower");for(float x:g.audio)check(x==0.f,"dry failure reached dry sum in zero-model fixture");canaries(g);
        // The successful wet prefix may remain; the full saturation owner is
        // explicitly not a transaction. Its failed leaf is still atomic.
    }
}
t::TapeDelaySettings settings(){t::TapeDelaySettings x;x.active=true;x.syncMode=0;x.timeMilliseconds=32.f;return x;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.tapeProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}
void armDryFailure(t::RecoveredTapeDelay& owner){auto& s=Access::core(owner).saturation;s.wet.current=1.f;s.wet.target=value(0x3f800081u);s.wet.remaining=256.f;s.dry.remaining=value(0x7fc55555u);}
void actualLatch(){
    const auto p=parameters();Block l{},r{};auto path=std::make_unique<d::NativeSignalPath>();path->prepare(48000,p);check(path->processStereoBlock32(l.data(),r.data()),"initial Native block rejected");auto& owner=Native::owner(*path);armDryFailure(owner);const auto ring=Access::core(owner).ring.writeIndex;
    check(!call([&]{return path->processStereoBlock32(l.data(),r.data());}),"Native swallowed gain false");check(path->tapeRequiresExplicitPrepare()&&Access::core(owner).ring.writeIndex==ring&&word(Access::core(owner).saturation.wet.current)==0x3f800010u,"Native failed before wet or continued ring/lost gain latch");
    path->setParameters(p);path->recoverFromNonFinite();check(path->tapeRequiresExplicitPrepare(),"snapshot/nonfinite recovery cleared gain latch");path->prepare(48000,p);check(!path->tapeRequiresExplicitPrepare()&&path->processStereoBlock32(l.data(),r.data()),"Native explicit prepare failed gain recovery");
    auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter prepare rejected");Native::quantum(*adapter);auto& ap=Native::path(*adapter);armDryFailure(Native::owner(ap));const auto f0=image(Native::from(*adapter,0)),f1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
    check(call([&]{Native::quantum(*adapter);return true;}),"unreachable adapter wrapper");check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1&&ap.tapeRequiresExplicitPrepare(),"Adapter lost gain rejection");check(image(Native::from(*adapter,0))==f0&&image(Native::from(*adapter,1))==f1&&Native::queued(*adapter)==queued,"gain-rejected quantum reached resampler/FIFO");
    adapter->setParameters(p);check(Native::rejected(*adapter)&&ap.tapeRequiresExplicitPrepare(),"Adapter snapshot cleared gain latch");check(adapter->prepare(48000,p)&&!ap.tapeRequiresExplicitPrepare(),"Adapter prepare failed gain recovery");
}
}

int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);independentRamp64();qualifiedViews();snapAndSignedZero();finiteSnapWithOverflowingComparison();rejectionCases();wetDryStopOrder();actualLatch();}std::printf("%u Tape wet/dry gain view/dispatch checks; no new numeric goldens or Source calls\n",checks);return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
