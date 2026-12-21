// Written-only routing tests. Shared qualified leaves are not a new oracle.
#include "NativeAudioAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeSaturationAdapter.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>

namespace remaining_alloc {std::atomic<std::uint64_t> news{0},deletes{0};}
void* operator new(std::size_t n){remaining_alloc::news.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){remaining_alloc::news.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{remaining_alloc::deletes.fetch_add(1);std::free(p);}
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
namespace d=reloaded::dsp;namespace t=d::timefx::tape;namespace m=t::mac;namespace binding=m::binding;
using Profile=t::TapeProcessingProfile;using Block=std::array<float,32>;
using Access=t::MacTapeIntegrationTestAccess;using Native=d::NativeMacTapeIntegrationTestAccess;
unsigned checks=0;
void check(bool condition,const char* message){++checks;if(!condition)throw std::runtime_error(message);}
float value(std::uint32_t bits){float f;std::memcpy(&f,&bits,4);return f;}
std::uint32_t word(float f){std::uint32_t bits;std::memcpy(&bits,&f,4);return bits;}
template<class T>auto image(const T& x){static_assert(std::is_trivially_copyable_v<T>);std::array<unsigned char,sizeof(T)> out;std::memcpy(out.data(),&x,sizeof(T));return out;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0,fpcr":"=r"(x)::"memory");return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr,%0\nisb"::"r"(x):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t mode){fpcr(mode);}~FpScope(){fpcr(saved);}};
template<class F>bool call(F f){const auto n=remaining_alloc::news.load(),del=remaining_alloc::deletes.load(),env=fpcr();const bool result=f();check(n==remaining_alloc::news.load()&&del==remaining_alloc::deletes.load(),"controlled processing allocated/deleted C++ storage");check(env==fpcr(),"processing changed FPCR");return result;}
struct GuardedBlock {std::array<std::uint32_t,8> before{};Block audio{};std::array<std::uint32_t,8> after{};};
static_assert(sizeof(GuardedBlock)==192);
GuardedBlock audio(unsigned seed){GuardedBlock a;a.before.fill(0x10293847u);a.after.fill(0x56473829u);for(unsigned i=0;i<32;++i)a.audio[i]=float(int((i+seed)%9)-4)*0x1p-12f;return a;}
void canaries(const GuardedBlock& x){for(auto v:x.before)check(v==0x10293847u,"audio prefix overwritten");for(auto v:x.after)check(v==0x56473829u,"audio suffix overwritten");}
auto owners(t::TapeCoreState& s){return std::array<t::SourceGain20*,11>{{&s.feedbackGain,&s.filters.bands[1].gain,&s.filters.bands[0].gain,
    &s.heads[0].left,&s.heads[0].right,&s.heads[1].left,&s.heads[1].right,&s.heads[2].left,&s.heads[2].right,&s.heads[3].left,&s.heads[3].right}};}
auto gains(t::TapeCoreState& s){std::array<t::SourceGain20,11> out{};auto fields=owners(s);for(unsigned i=0;i<11;++i)std::memcpy(&out[i],fields[i],sizeof(out[i]));return out;}
void preserved(const t::SourceGain20& a,const t::SourceGain20& b){check(word(a.sampleRate)==word(b.sampleRate)&&word(a.milliseconds)==word(b.milliseconds)&&word(a.target)==word(b.target),"binding changed Fs/ms/target bits");}

// Explicit OWN supplied fixture, not a Source constructor or prepared default.
struct Fixture {
    t::TapeCoreState s{};t::TapeSaturationArena arena{};
    std::array<float,4096> ring{};std::array<t::TapeFractionalReader,4> readers{};
    t::TapeProcessingContext context{};
    Fixture(){
        check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,context),"fixture profile prepare failed");
        ring.fill(1.f);s.ring={ring.data(),4096,48000.f,0,0xaabbccddu};s.feedback.fill(1.f);s.feedbackController.fill(0x5a);s.tail=0x12345678u;
        s.gate={0.f,0.f,0.f,0.f,0.f,0.f,1.f,0.f};
        check(t::resetRecoveredTapeWowFlutter(s.modulation,48000,0.f,.5f),"OWN modulation fixture prepare failed");
        t::resetTapeSaturation(s.saturation,arena,48000,5.f);s.saturation.startupBlocks=15;
        s.saturation.wet={48000.f,10.f,0.f,0.f,0.f};s.saturation.dry={48000.f,10.f,1.f,1.f,0.f};
        for(unsigned j=0;j<2;++j){auto& band=s.filters.bands[j];band.parameters.fill(static_cast<std::uint8_t>(0x40+j));band.tail.fill(static_cast<std::uint8_t>(0x60+j));
            band.filter.sampleRate=value(0x7fc01234u);band.filter.frequency=value(0x7f800000u);band.filter.q=value(0xff800000u);band.filter.gain=value(0x7fc04321u);band.filter.type=0xffffffffu;
            band.filter.scale=j?.5f:1.25f;band.filter.coefficients={1.f,0.f,0.f,0.f,0.f};band.filter.history={.125f*float(j+1),-.0625f*float(j+1),value(0x7fc05432u),value(0xff800000u)};
        }
        for(unsigned h=0;h<4;++h){auto& rd=readers[h];rd.ring=&s.ring;rd.targetMilliseconds=rd.currentMilliseconds=16.f+float(h);rd.lastMilliseconds=0.f;rd.sampleRate=rd.sampleRateCopy=48000.f;rd.opaqueFlag=0x01020300u+h;rd.upCoefficient=rd.downCoefficient=0.f;s.readers[h]=&rd;s.heads[h].parameters.fill(static_cast<std::uint8_t>(0x70+h));}
        auto fields=owners(s);for(unsigned i=0;i<11;++i){auto& g=*fields[i];g.sampleRate=value(0x7fc10000u+i);g.milliseconds=value(0xffc20000u+i);g.current=1.f+float(i)*.0625f;g.target=g.current+.5f;g.remaining=256.f+float(i)*32.f;}
        s.feedbackGain.current=1.f;s.feedbackGain.target=value(0x3f800081u);s.feedbackGain.remaining=256.f;
    }
    Fixture(const Fixture&)=delete;Fixture& operator=(const Fixture&)=delete;
};
auto coreImage(t::TapeCoreState s){s.ring.samples=nullptr;s.readers.fill(nullptr);s.modulation.ring=nullptr;s.modulation.model.wowTable=nullptr;s.modulation.model.flutterTable=nullptr;s.saturation.arenaVector.fill(nullptr);s.saturation.weights.fill(nullptr);s.saturation.biases=nullptr;s.saturation.states.fill(nullptr);return image(s);}
auto readerImage(t::TapeFractionalReader s){s.ring=nullptr;return image(s);}
void bindings(const Fixture& f){check(f.s.ring.samples==f.ring.data()&&f.s.modulation.ring==f.s.modulation.ringStorage.data(),"owned ring binding changed");for(unsigned i=0;i<4;++i)check(f.s.readers[i]==&f.readers[i]&&f.readers[i].ring==&f.s.ring,"reader binding changed");check(f.s.modulation.model.wowTable==t::recoveredWowTable().data()&&f.s.modulation.model.flutterTable==t::recoveredFlutterTable().data(),"OWN fixture table binding changed");check(f.s.saturation.arenaVector[0]==f.arena.values.data()&&f.s.saturation.weights[0]==f.arena.values.data(),"arena binding changed");}
void equal(const Fixture& a,const Fixture& b){check(coreImage(a.s)==coreImage(b.s),"declared core state differs from explicit shared-leaf composition");check(image(a.arena)==image(b.arena)&&image(a.ring)==image(b.ring),"arena or echo ring differs");for(unsigned i=0;i<4;++i)check(readerImage(a.readers[i])==readerImage(b.readers[i]),"reader state differs");check(image(a.context)==image(b.context),"context status differs");bindings(a);bindings(b);}
struct Trace {std::array<unsigned,11> attempts{};std::array<Block,4> raw{};unsigned reachedHeads=0;};
bool refGain(float* block,t::SourceGain20& gain,t::TapeProcessingContext& c,unsigned id,Trace& trace){++trace.attempts[id];return binding::processSourceGain32(block,gain,c);}
bool refBand(float* block,t::TapeSourceBand& band,t::TapeProcessingContext& c,unsigned id,Trace& trace){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    const auto& v=band.filter.coefficients;const m::BiquadCoefficients coefficients{v[0],v[1],v[2],v[3],v[4]};m::BiquadHistory h{band.filter.history[0],band.filter.history[1]};
    if(!m::biquadBlock32({block,32},{&coefficients,&h})){t::rejectTapeProcessing(c);return false;}band.filter.history[0]=h.z1;band.filter.history[1]=h.z2;
    for(unsigned i=0;i<32;++i)block[i]=band.filter.scale*block[i];return refGain(block,band.gain,c,id,trace);
}
// This reference never calls the changed core/band wrappers. It composes the
// already-qualified gain, downmix/Biquad/reader/gate/saturation and checked
// Mac wow/flutter binding (covered separately; this is no numeric oracle).
bool reference(Block& left,Block& right,Fixture& f,Trace& trace){
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto& s=f.s;auto& c=f.context;Block mono{};if(!m::downmixBlock32({mono.data(),32},{left.data(),32},{right.data(),32})){t::rejectTapeProcessing(c);return false;}
    if(!refGain(s.feedback.data(),s.feedbackGain,c,0,trace))return false;for(unsigned i=0;i<32;++i)mono[i]=mono[i]+s.feedback[i];
    if(!t::processTapeMacGateBlock32(mono.data(),s.gate,c))return false;
    if(!t::processTapeMacWowFlutterBlock32(mono.data(),s.modulation,c))return false;
    if(!t::processTapeMacSaturationBlock32(mono.data(),s.saturation,f.arena,c))return false;
    if(!refBand(mono.data(),s.filters.bands[1],c,1,trace)||!refBand(mono.data(),s.filters.bands[0],c,2,trace))return false;
    for(unsigned i=0;i<32;++i){s.ring.samples[s.ring.writeIndex]=mono[i];++s.ring.writeIndex;if(s.ring.writeIndex>=s.ring.size)s.ring.writeIndex-=s.ring.size;}
    left.fill(0.f);right.fill(0.f);
    for(unsigned h=0;h<4;++h){auto& rd=f.readers[h];const m::ReaderParameters params{rd.targetMilliseconds,rd.sampleRate,rd.upCoefficient,rd.downCoefficient};m::ReaderHistory history{rd.currentMilliseconds,rd.lastMilliseconds};const m::RingReadView view{s.ring.samples,static_cast<std::size_t>(s.ring.size),s.ring.writeIndex};Block l{},r{};
        if(!m::readerBlock32({l.data(),32},{&params,&history,view})){t::rejectTapeProcessing(c);return false;}rd.currentMilliseconds=history.currentMilliseconds;rd.lastMilliseconds=history.lastMilliseconds;trace.raw[h]=l;trace.reachedHeads=h+1;
        if(h==3)s.feedback=l;r=l;if(!refGain(l.data(),s.heads[h].left,c,3+2*h,trace)||!refGain(r.data(),s.heads[h].right,c,4+2*h,trace))return false;
        for(unsigned i=0;i<32;++i){left[i]=l[i]+left[i];right[i]=r[i]+right[i];}
    }
    return true;
}

void allElevenTwice(){
    Fixture actual,expected;const auto before=gains(actual.s);Trace trace;
    for(unsigned pass=0;pass<2;++pass){auto l=audio(pass),r=audio(pass+3);l.audio.fill(0.f);r.audio.fill(0.f);auto el=l.audio,er=r.audio;const auto passBefore=gains(actual.s);const auto modWrite=actual.s.modulation.writeIndex;
        check(call([&]{return t::processTapeCoreBlock32(l.audio.data(),r.audio.data(),actual.s,actual.arena,actual.context);}),"finite eleven-owner core rejected");check(call([&]{return reference(el,er,expected,trace);}),"explicit core composition rejected");
        check(image(l.audio)==image(el)&&image(r.audio)==image(er),"L/R audio differs from explicit gain wiring/order");equal(actual,expected);canaries(l);canaries(r);
        const auto after=gains(actual.s);for(unsigned id=0;id<11;++id){preserved(after[id],before[id]);check(after[id].remaining==before[id].remaining-float(32*(pass+1)),"owner was not advanced exactly once per block");check(trace.attempts[id]==pass+1,"reference owner count differs");}
        // Existing frozen dyadic64 endpoint/countdown proof, not a new oracle.
        check(word(actual.s.feedbackGain.current)==(pass?0x3f800020u:0x3f800010u)&&word(actual.s.feedbackGain.remaining)==(pass?0x43400000u:0x43600000u),"feedback binding differs from accepted dyadic64 endpoint");
        // OWN gate is explicitly open and amplitude is1(level0). Its modulation
        // ring therefore retains all32 actual feedback-gain products before
        // the later head3 overwrite; no captured/generated expected PCM.
        const std::uint32_t first=pass?0x3f800010u:0x3f800000u;
        for(unsigned i=0;i<32;++i)check(word(actual.s.modulation.ringStorage[(modWrite+i)%t::tapeModulationRingSize])==first+i,"feedback gain64 differs from frozen dyadic words");
        for(float x:trace.raw[3])check(word(x)==0x3f800000u,"old-ring fixture does not supply the declared unity feedback");
        check(image(actual.s.feedback)==image(trace.raw[3]),"head3 feedback was captured after its gains");Block scaled=trace.raw[3];t::SourceGain20 head=passBefore[9];auto c=expected.context;check(binding::processSourceGain32(scaled.data(),head,c),"raw-feedback contrast failed");check(image(scaled)!=image(actual.s.feedback),"head3 raw/processed witness is not discriminating");
    }
}
void everyFailurePrefix(){
    for(unsigned bad=0;bad<11;++bad){Fixture actual,expected;owners(actual.s)[bad]->current=value(0x7fc30000u+bad);owners(expected.s)[bad]->current=value(0x7fc30000u+bad);const auto before=gains(actual.s);const auto gate=image(actual.s.gate);const auto wow=image(actual.s.modulation.ringStorage);const auto band0=image(actual.s.filters.bands[0]);const auto band1History=image(actual.s.filters.bands[1].filter.history);auto l=audio(bad),r=audio(bad+2);const auto leftBefore=l.audio,rightBefore=r.audio;auto el=l.audio,er=r.audio;Trace trace;
        check(!call([&]{return t::processTapeCoreBlock32(l.audio.data(),r.audio.data(),actual.s,actual.arena,actual.context);}),"gain rejection swallowed by core");check(!call([&]{return reference(el,er,expected,trace);}),"reference did not reach selected rejection");equal(actual,expected);check(image(l.audio)==image(el)&&image(r.audio)==image(er),"failure output prefix differs");canaries(l);canaries(r);check(!actual.context.valid&&actual.context.requiresPrepare,"same-context gain rejection not latched");
        const auto after=gains(actual.s);for(unsigned id=0;id<11;++id){preserved(after[id],before[id]);check(trace.attempts[id]==(id<=bad?1u:0u),"reference did not stop at exact owner");if(id<bad)check(after[id].remaining==before[id].remaining-32.f,"earlier owner prefix did not commit once");else check(image(after[id])==image(before[id]),"failed or later owner changed");}
        if(bad==0){check(image(actual.s.gate)==gate&&image(actual.s.modulation.ringStorage)==wow&&actual.s.ring.writeIndex==0,"feedback failure continued into gate/wow/ring");check(image(l.audio)==image(leftBefore)&&image(r.audio)==image(rightBefore),"feedback failure published local downmix");}
        if(bad==1){check(image(actual.s.filters.bands[1].filter.history)!=band1History&&image(actual.s.filters.bands[0])==band0&&actual.s.ring.writeIndex==0,"band1 failure did not follow Biquad or continued band0/ring");}
        if(bad==2)check(actual.s.ring.writeIndex==0&&actual.s.filters.bands[0].filter.history[0]==0.f&&actual.s.filters.bands[0].filter.history[1]==0.f,"band0 failure was preflight or continued ring");
        if(bad>=3){const unsigned h=(bad-3)/2;check(actual.s.ring.writeIndex==32&&trace.reachedHeads==h+1&&actual.readers[h].lastMilliseconds==16.f+float(h),"head failure did not reach reader after ring write");if(h<3)check(actual.readers[h+1].lastMilliseconds==0.f,"head failure continued next reader");if((bad-3)&1u)check(owners(actual.s)[bad-1]->remaining==before[bad-1].remaining-32.f,"right failure skipped prior left update");if(h==3)check(image(actual.s.feedback)==image(trace.raw[3]),"head3 rejected before raw feedback capture");}
        const auto state=coreImage(actual.s);const auto ring=image(actual.ring);const auto aa=image(actual.arena);const auto xl=l.audio,xr=r.audio;check(!t::processTapeCoreBlock32(l.audio.data(),r.audio.data(),actual.s,actual.arena,actual.context),"latched core processed again");check(coreImage(actual.s)==state&&image(actual.ring)==ring&&image(actual.arena)==aa&&image(l.audio)==image(xl)&&image(r.audio)==image(xr),"latched core changed prefix");
    }
}
t::TapeDelaySettings settings(){t::TapeDelaySettings x;x.active=true;x.syncMode=0;x.timeMilliseconds=32.f;return x;}
d::NativeSignalParameters parameters(){d::NativeSignalParameters p;p.tapeProcessingProfile=Profile::experimentalMacPrimitives;p.gateEnabled=p.ampEnabled=p.cabinetEnabled=p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}
void nativeAdapterRecovery(){
    const auto p=parameters();Block l{},r{};auto native=std::make_unique<d::NativeSignalPath>();native->prepare(48000,p);check(native->processStereoBlock32(l.data(),r.data()),"initial Native core failed");auto& core=Access::core(Native::owner(*native));const auto old=core.ring.writeIndex;const auto size=core.ring.size;const float headCurrent=core.heads[3].right.current;core.heads[3].right.current=value(0x7fc45678u);
    check(!call([&]{return native->processStereoBlock32(l.data(),r.data());}),"Native swallowed last-head gain failure");check(native->tapeRequiresExplicitPrepare()&&core.ring.writeIndex==(old+32)%size,"Native last-head fixture failed early or lost latch");
    // Repair only the test-injected field. Warm prepare preserves head current;
    // it is not a general invalid-state reset. Even with valid supplied values,
    // snapshots and generic recovery must not clear the already-latched epoch.
    core.heads[3].right.current=headCurrent;native->setParameters(p);native->recoverFromNonFinite();check(native->tapeRequiresExplicitPrepare(),"Native snapshot/nonfinite recovery cleared gain latch");native->prepare(48000,p);check(!native->tapeRequiresExplicitPrepare()&&native->processStereoBlock32(l.data(),r.data()),"Native prepare failed valid-state epoch recovery");
    auto adapter=std::make_unique<d::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter prepare failed");Native::quantum(*adapter);auto& path=Native::path(*adapter);auto& a=Access::core(Native::owner(path));const auto cursor=a.ring.writeIndex;const float feedbackCurrent=a.feedbackGain.current;a.feedbackGain.current=value(0x7fc87654u);const auto f0=image(Native::from(*adapter,0)),f1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);check(call([&]{Native::quantum(*adapter);return true;}),"unreachable Adapter quantum");
    check(Native::rejected(*adapter)&&path.tapeRequiresExplicitPrepare()&&adapter->graphRejectedBlocks()==1&&a.ring.writeIndex==cursor,"Adapter lost early feedback rejection");check(image(Native::from(*adapter,0))==f0&&image(Native::from(*adapter,1))==f1&&Native::queued(*adapter)==queued,"rejected feedback quantum reached resampler/FIFO");a.feedbackGain.current=feedbackCurrent;adapter->setParameters(p);check(Native::rejected(*adapter)&&path.tapeRequiresExplicitPrepare(),"Adapter snapshot cleared gain latch");check(adapter->prepare(48000,p)&&!path.tapeRequiresExplicitPrepare(),"Adapter explicit prepare failed epoch recovery");
}
}
int main(){try{for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);allElevenTwice();everyFailurePrefix();nativeAdapterRecovery();}std::printf("%u Tape remaining-eleven gain wiring/prefix checks; shared-leaf composition, no new oracle\n",checks);return 0;}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
