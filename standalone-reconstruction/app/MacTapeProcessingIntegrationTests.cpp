// WRITTEN_ONLY. No official PCM, Source process or new numeric generator.
#include "NativeParameterBinding.h"
#include "../dsp/timefx/tape/RecoveredTapeControls.hpp"
#include "../dsp/timefx/tape/RecoveredTapeHeads.hpp"
#include "../dsp/NativeAudioAdapter.hpp"
#include "TapeMacBiquadGoldens.hpp"
#include "TapeMacCompNumericGoldens.hpp"
#include <algorithm>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <initializer_list>
#include <limits>
#include <memory>
#include <new>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace tape_integration_alloc {std::atomic<std::uint64_t> calls{0};}
void* operator new(std::size_t n){tape_integration_alloc::calls.fetch_add(1);if(auto* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void* operator new(std::size_t n,std::align_val_t a){tape_integration_alloc::calls.fetch_add(1);void* p=nullptr;if(!::posix_memalign(&p,static_cast<std::size_t>(a),n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p)noexcept{std::free(p);}void operator delete[](void* p)noexcept{std::free(p);}
void operator delete(void* p,std::size_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t)noexcept{std::free(p);}
void operator delete(void* p,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::align_val_t)noexcept{std::free(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{std::free(p);}

namespace reloaded::dsp::timefx::tape {
struct MacTapeIntegrationTestAccess {
    static auto& object(RecoveredTapeDelay& p){return p.object;}
    static auto& core(RecoveredTapeDelay& p){return p.object.dsp.core;}
    static auto& arena(RecoveredTapeDelay& p){return p.arena;}
    static auto& context(RecoveredTapeDelay& p){return p.processing;}
};
}
namespace reloaded::dsp {
struct NativeMacTapeIntegrationTestAccess {
    static auto& owner(NativeSignalPath& p){return *p.tapeDelay;}
    static auto& path(NativeAudioAdapter& p){return p.path;}
    static const auto& from(const NativeAudioAdapter& p,unsigned ch){return p.fromInternal[ch];}
    static bool rejected(const NativeAudioAdapter& p){return p.graphRejected;}
    static bool pending(const NativeAudioAdapter& p){return p.parametersPending;}
    static std::size_t queued(const NativeAudioAdapter& p){return p.queued;}
    static const auto& parameters(const NativeAudioAdapter& p){return p.parameters;}
    static void quantum(NativeAudioAdapter& p){for(auto& c:p.internal)c.fill(0.f);p.internalCount=32;p.processInternalBlock();}
};
}
namespace {
namespace dsp=reloaded::dsp;namespace t=dsp::timefx::tape;
using Profile=t::TapeProcessingProfile;using Access=t::MacTapeIntegrationTestAccess;using Native=dsp::NativeMacTapeIntegrationTestAccess;
using Block=std::array<float,32>;
unsigned checks=0;
void check(bool v,const char* label){++checks;if(!v)throw std::runtime_error(label);}
float value(std::uint32_t v){float x;std::memcpy(&x,&v,4);return x;}
std::uint32_t word(float v){std::uint32_t x;std::memcpy(&x,&v,4);return x;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v)::"memory");return v;}
void fpcr(std::uint64_t v){asm volatile("msr fpcr, %0\nisb"::"r"(v):"memory");}
struct FpScope {std::uint64_t saved=fpcr();explicit FpScope(std::uint64_t v){fpcr(v);}~FpScope(){fpcr(saved);}};
template<class F>bool invoke(F&& f){const auto n=tape_integration_alloc::calls.load(),environment=fpcr();const bool ok=f();check(n==tape_integration_alloc::calls.load(),"controlled call allocated C++ storage");check(environment==fpcr(),"Tape call changed inherited FPCR");return ok;}
template<std::size_t N>void same(const std::array<float,N>& a,const std::array<float,N>& b){for(unsigned i=0;i<N;++i)check(word(a[i])==word(b[i]),"float array differs");}
void same(float a,float b){check(word(a)==word(b),"float differs");}
template<class T>auto image(const T& object){static_assert(std::is_trivially_copyable_v<T>);std::array<std::uint8_t,sizeof(T)> bytes;std::memcpy(bytes.data(),&object,sizeof(T));return bytes;}
template<class T,std::size_t N>void unchanged(const T& object,const std::array<std::uint8_t,N>& before){static_assert(sizeof(T)==N);check(image(object)==before,"OWN object changed across rejected boundary");}
struct Audio {std::uint32_t before=0x1234abcdu;Block left{},right{};std::uint32_t after=0x8765ef01u;bool intact()const{return before==0x1234abcdu&&after==0x8765ef01u;}};
void fill(Audio& a,unsigned block=0){for(unsigned i=0;i<32;++i){a.left[i]=float(int((i+block*5)%31)-15)*0x1p-10f;a.right[i]=-a.left[i];}}
t::TapeDelaySettings settings(){t::TapeDelaySettings s;s.active=true;s.syncMode=0;s.timeMilliseconds=32.f;return s;}
dsp::NativeSignalParameters parameters(Profile profile){dsp::NativeSignalParameters p;p.tapeProcessingProfile=profile;p.gateEnabled=false;p.ampEnabled=false;p.cabinetEnabled=false;p.pedalsEnabled=false;p.postEffectsEnabled=true;p.tapeDelay=settings();p.reverb.active=false;return p;}
void sameGain(const t::SourceGain20& a,const t::SourceGain20& b){same(a.sampleRate,b.sampleRate);same(a.milliseconds,b.milliseconds);same(a.current,b.current);same(a.target,b.target);same(a.remaining,b.remaining);}
void samePEObservables(const t::RecoveredTapeDelay& a,const t::RecoveredTapeDelay& b){
    const auto& x=a.state().dsp;const auto& y=b.state().dsp;const auto& c=x.core;const auto& d=y.core;
    same(a.saturationArena().values,b.saturationArena().values);same(c.feedback,d.feedback);
    check(c.ring.writeIndex==d.ring.writeIndex&&c.ring.size==d.ring.size,"PE echo cursor differs");
    same(c.gate.fastPower,d.gate.fastPower);same(c.gate.slowPower,d.gate.slowPower);same(c.gate.envelope,d.gate.envelope);
    for(unsigned i=0;i<2;++i){same(c.filters.bands[i].filter.coefficients,d.filters.bands[i].filter.coefficients);same(c.filters.bands[i].filter.history,d.filters.bands[i].filter.history);sameGain(c.filters.bands[i].gain,d.filters.bands[i].gain);}
    for(unsigned i=0;i<4;++i){const auto& m=*c.readers[i];const auto& n=*d.readers[i];same(m.currentMilliseconds,n.currentMilliseconds);same(m.lastMilliseconds,n.lastMilliseconds);same(m.targetMilliseconds,n.targetMilliseconds);same(m.upCoefficient,n.upCoefficient);same(m.downCoefficient,n.downCoefficient);sameGain(c.heads[i].left,d.heads[i].left);sameGain(c.heads[i].right,d.heads[i].right);}
    check(c.modulation.writeIndex==d.modulation.writeIndex,"PE modulation cursor differs");same(c.modulation.ringStorage,d.modulation.ringStorage);
    same(c.modulation.model.wowPhase,d.modulation.model.wowPhase);same(c.modulation.model.flutterPhase,d.modulation.model.flutterPhase);
    same(c.saturation.previousDrive,d.saturation.previousDrive);same(c.saturation.dcCurrent,d.saturation.dcCurrent);same(c.saturation.dcFilter,d.saturation.dcFilter);
    check(c.saturation.startupBlocks==d.saturation.startupBlocks&&x.latencyIndex==y.latencyIndex,"PE startup/alignment differs");
    for(unsigned i=0;i<4;++i)same(x.latencyRings[i],y.latencyRings[i]);
}

void profileAndBinder(){
    check(dsp::NativeSignalParameters{}.tapeProcessingProfile==Profile::windowsPe,"Native default stopped being PE");
    reloaded::contracts::PresetDocument empty;const auto mapped=reloaded::app::nativeParametersFromPreset(empty);
    check(mapped.tapeProcessingProfile==Profile::experimentalMacPrimitives,"real ARM64 binder did not select Tape profile");
    check(mapped.reverbProcessingProfile==dsp::timefx::late::ReverbProcessingProfile::experimentalMacPrimitives,"real ARM64 binder did not select Reverb profile");
    check(dsp::NativeSignalParameters{}.reverbProcessingProfile==dsp::timefx::late::ReverbProcessingProfile::windowsPe,"Native Reverb default stopped being PE");
    t::TapeProcessingContext c;check(t::tapeProcessingSupported(c),"default PE context rejected");
    check(invoke([&]{return t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,c);}),"Mac metadata prepare rejected");
    check(!invoke([&]{return t::prepareTapeProcessing(Profile::experimentalMacPrimitives,44100.f,c);})&&c.requiresPrepare,"Mac invalidrate accepted");
    check(!invoke([&]{return t::prepareTapeProcessing(static_cast<Profile>(240),48000.f,c);})&&c.requiresPrepare,"unknownprofile fell back");
    {FpScope unsupported(std::uint64_t{1}<<22);check(!invoke([&]{return t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,c);}),"Mac badFP accepted");}
    check(invoke([&]{return t::prepareTapeProcessing(Profile::windowsPe,44100.f,c);})&&!c.requiresPrepare,"PE acquired new rate/FP restriction");
}
void preparedPanEndpoints(){
    auto owner=std::make_unique<t::RecoveredTapeDelay>();const auto s=settings();
    check(owner->prepare(48000.f,s,Profile::windowsPe),"Tape PE prepare rejected");
    auto crossWord=[&](unsigned head,bool right){
        const auto& gains=owner->state().dsp.core.heads[head];
        return word(right?gains.right.target:gains.left.target);
    };
    check(crossWord(2,true)==0&&crossWord(3,false)==0,"PE endpoint gain changed");
    check(owner->prepare(48000.f,s,Profile::experimentalMacPrimitives),"Tape Mac reprepare rejected");
    check(crossWord(2,true)==0x32c00000u&&crossWord(3,false)==0x32c00000u,
          "Mac preparation rounded away the fused endpoint gains");
}
void bandAdapterGoldens(){
    for(const auto& v:comp_biquad_oracle::vectors)for(unsigned selected=0;selected<2;++selected){
        std::array<t::TapeSourceBand,2> bands{};
        for(auto& b:bands){b.parameters.fill(0x55);b.tail.fill(0xaa);b.filter.coefficients={{value(v.coefficients[0]),value(v.coefficients[1]),value(v.coefficients[2]),value(v.coefficients[3]),value(v.coefficients[4])}};b.filter.history={{value(v.initialState[0]),value(v.initialState[1]),.25f,-.375f}};b.filter.scale=1.f;b.gain={48000.f,10.f,1.f,1.f,0.f};}
        const auto unselected=image(bands[1-selected]);const auto controls=bands[selected];t::TapeProcessingContext c;
        check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000.f,c),"band context prepare rejected");
        for(unsigned block=0;block<2;++block){Block audio;for(unsigned i=0;i<32;++i)audio[i]=value(v.input[block*32+i]);
            check(invoke([&]{return t::processTapeMacCoreBandBlock32(audio.data(),bands[selected],c);}),"typed coreband rejected oracle");
            for(unsigned i=0;i<32;++i)check(word(audio[i])==v.macOutput[block*32+i],"typed band output differs from Fraction");
            check(word(bands[selected].filter.history[0])==v.macZ1[block*32+31]&&word(bands[selected].filter.history[1])==v.macZ2[block*32+31],"typed band history differs");
            same(bands[selected].filter.history[2],.25f);same(bands[selected].filter.history[3],-.375f);
            same(bands[selected].filter.coefficients,controls.filter.coefficients);check(bands[selected].parameters==controls.parameters&&bands[selected].tail==controls.tail,"band control storage changed");unchanged(bands[1-selected],unselected);
        }
    }
    const auto& d=comp_oracle::dot[0];check(d.expected==0x33800001u,"dot0 input changed");
    for(unsigned selected=0;selected<2;++selected){std::array<t::TapeSourceBand,2> b{};b[selected].filter.coefficients={{value(d.weights[0]),0,0,0,0}};b[selected].filter.history={{value(d.bias),0,.25f,-.375f}};b[selected].filter.scale=1;b[selected].gain={48000,10,1,1,0};Block a;a.fill(value(d.inputs[0]));t::TapeProcessingContext c;check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,c),"dot context rejected");check(invoke([&]{return t::processTapeMacCoreBandBlock32(a.data(),b[selected],c);}),"dot adapter rejected");check(word(a[0])==d.expected,"dot adapter retained PE association");}
}
void readerAndGateAdapters(){
    std::array<float,64> storage;for(unsigned i=0;i<64;++i)storage[i]=i%2?0.f:1.f;const auto saved=storage;
    t::TapeRingDescriptor ring{storage.data(),64,2222.f,0,0xabcdef01u};
    std::array<t::TapeFractionalReader,4> readers{};
    for(unsigned head=0;head<4;++head){readers[head]={&ring,1.f,1.f,0x12340000u+head,1000.f,2000.f+float(head),.25f,.5f,0.f,0.f,1.f};const auto before=readers[head];t::TapeProcessingContext c;check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,c),"reader context rejected");
        for(unsigned block=0;block<2;++block){ring.writeIndex=static_cast<std::int32_t>(block*32);Block a;
            check(invoke([&]{return t::readTapeMacHeadBlock32(a.data(),readers[head],c);}),"typed reader rejected");
            for(unsigned i=0;i<32;++i)check(word(a[i])==(i%2?0x3f7fffffu:0x334c0000u),"typed reader mapped wrong field/index");
            check(image(readers[head])==image(before),"constant physical reader/unusedfields changed");same(storage,saved);}
    }
    storage.fill(.5f);storage[62]=value(0x3f800001u);storage[63]=value(0xb34c0000u);ring.writeIndex=0;
    t::TapeProcessingContext c;check(t::prepareTapeProcessing(Profile::experimentalMacPrimitives,48000,c),"interp context rejected");Block audio;
    check(invoke([&]{return t::readTapeMacHeadBlock32(audio.data(),readers[0],c);}),"typed interpolation rejected");check(word(audio[0])==0x27cc0000u,"typed interpolation fields differ");
    t::TapeGateState gate{0,0,value(0x3f800001u),.5f,0,0,value(0x33800000u),0};audio.fill(1.f);
    check(invoke([&]{return t::processTapeMacGateBlock32(audio.data(),gate,c);}),"typed gate rejected");check(word(audio[0])==0xb37ffffeu,"typed gate fields differ");
}

// These instruction references and the three rational witnesses were fixed in
// CONTRACT.json before this overlay. They read no candidate/reference audio.
float affineReference(float input){
    float clamped,result;const float upper=340.f,lower=110.f;
    const float slope=value(0xbb8e7835u),intercept=value(0x3fbd37a7u);
    asm volatile("fminnm %s0, %s2, %s3\n\tfmaxnm %s0, %s0, %s4\n\tfmadd %s1, %s0, %s5, %s6"
        :"=&w"(clamped),"=w"(result):"w"(input),"w"(upper),"w"(lower),"w"(slope),"w"(intercept));
    return result;
}
float peShapeReference(float input){
    const float bounded=std::clamp(input,110.f,340.f),lower=110.f,one=1.f,k=value(0x3b8e7835u);
    float delta,product,result;
    asm volatile("fsub %s0, %s3, %s4\n\tfmul %s1, %s0, %s5\n\tfsub %s2, %s6, %s1"
        :"=&w"(delta),"=&w"(product),"=w"(result):"w"(bounded),"w"(lower),"w"(k),"w"(one));
    return result;
}
float controlStepReference(float target,float current,std::uint32_t blocks){
    float result;const float divisor=float(blocks?blocks:1);
    asm volatile("fsub %s0, %s1, %s2\n\tfdiv %s0, %s0, %s3"
        :"=&w"(result):"w"(target),"w"(current),"w"(divisor));return result;
}
float controlAdvanceReference(float current,float step){
    float result;asm volatile("fadd %s0, %s1, %s2":"=w"(result):"w"(step),"w"(current));return result;
}
template<class T>T controlRead(const t::RecoveredTapeDelay& owner,unsigned offset){
    T result;std::memcpy(&result,reinterpret_cast<const std::uint8_t*>(&owner.state())+offset,sizeof(T));return result;
}
template<class T>void controlWrite(t::RecoveredTapeDelay& owner,unsigned offset,const T& input){
    std::memcpy(reinterpret_cast<std::uint8_t*>(&Access::object(owner))+offset,&input,sizeof(T));
}
void shapeRecords(const t::RecoveredTapeDelay& owner,float expected){
    for(unsigned offset:{0xff8u,0x11d0u}){
        const auto p=controlRead<t::TapeControlParameter>(owner,offset);
        same(p.target,expected);same(p.current,expected);
        check(p.remaining==0&&(p.flags&255u)==0,"forced/instant shape did not finish the original control policy");
    }
}
void controllerAffineRoutes(){
    struct Witness{std::uint32_t input,mac,pe;};
    constexpr Witness witnesses[]={{0x42dc0000u,0x3f800000u,0x3f800000u},{0x43610000u,0x3f000001u,0x3f000000u},{0x43aa0000u,0x339c0000u,0x33800000u}};
    for(const auto w:witnesses){
        check(word(affineReference(value(w.input)))==w.mac,"independent affine reference failed rational witness");
        check(word(peShapeReference(value(w.input)))==w.pe,"independent PE reference failed rational witness");
    }
    constexpr std::uint32_t times[]={0x41800000u,0x42dbffffu,0x42dc0000u,0x42dc0001u,0x43610000u,0x43a9ffffu,0x43aa0000u,0x43aa0001u,0x451c4000u};
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives}){
        const auto expected=[&](float x){return profile==Profile::windowsPe?peShapeReference(x):affineReference(x);};
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.timeMilliseconds=225.f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"time-shape cold final updater rejected");shapeRecords(*owner,expected(225.f));
        for(const auto input:times){
            s.timeMilliseconds=value(input);check(invoke([&]{return owner->setSettings(s);}),"time-shape settings rejected");Audio a;
            check(invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"time-shape hot owner rejected");
            shapeRecords(*owner,expected(s.timeMilliseconds));check(a.intact(),"time-shape hot canary changed");
            check(invoke([&]{return owner->prepare(48000,s,profile);}),"time-shape reused forced updater rejected");shapeRecords(*owner,expected(s.timeMilliseconds));
            check(invoke([&]{return owner->resetForSettings(s);}),"time-shape declared reset rejected");shapeRecords(*owner,expected(s.timeMilliseconds));
            check(invoke([&]{return owner->reinitializeForSettings(s);}),"time-shape owned fresh recovery rejected");shapeRecords(*owner,expected(s.timeMilliseconds));
        }
        // The current epoch must not choose the requested prepare's affine.
        s.timeMilliseconds=225.f;const auto other=profile==Profile::windowsPe?Profile::experimentalMacPrimitives:Profile::windowsPe;
        check(invoke([&]{return owner->prepare(48000,s,other);}),"time-shape declared profile change rejected");
        shapeRecords(*owner,other==Profile::windowsPe?peShapeReference(225.f):affineReference(225.f));
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"time-shape declared profile return rejected");shapeRecords(*owner,expected(225.f));
    }
    // Legacy public controller API keeps its PE policy even on supplied state
    // originating from a Mac owner. No Source callback pointer is executed.
    auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.timeMilliseconds=340.f;
    check(owner->prepare(48000,s,Profile::experimentalMacPrimitives),"legacy controller test setup rejected");shapeRecords(*owner,value(0x339c0000u));
    check(invoke([&]{t::updateRecoveredTapeController(Access::object(*owner),true);return true;}),"legacy updater call failed");shapeRecords(*owner,value(0x33800000u));
    // Distinct provided-time slots prove selection; top-level callbacks are
    // already quiescent. These OWN addresses are not a native ABI assertion.
    for(const std::int32_t sync:{0,1,2}){
        controlWrite(*owner,0x38c,sync);controlWrite(*owner,0x388,std::uint8_t{0});
        controlWrite(*owner,0x394,225.f);controlWrite(*owner,0x3a4,340.f);Audio a;
        check(invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"selected time slot route rejected");
        shapeRecords(*owner,affineReference(sync==0?225.f:340.f));check(a.intact(),"selected slot canary changed");
    }
    auto p=parameters(Profile::experimentalMacPrimitives);p.tapeDelay.timeMilliseconds=225.f;
    auto native=std::make_unique<dsp::NativeSignalPath>();native->prepare(48000,p);check(native->tapeProcessingProfileSupported(),"Native affine profile rejected");shapeRecords(Native::owner(*native),value(0x3f000001u));
    auto adapter=std::make_unique<dsp::NativeAudioAdapter>();check(adapter->prepare(48000,p),"Adapter affine profile rejected");shapeRecords(Native::owner(Native::path(*adapter)),value(0x3f000001u));
}
void controllerAffineRecordTransitions(){
    for(const bool forced:{false,true}){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.timeMilliseconds=225.f;
        check(owner->prepare(48000,s,Profile::experimentalMacPrimitives),"record transition setup rejected");
        std::array<t::TapeControlParameter,2> expected{};unsigned index=0;
        for(unsigned offset:{0xff8u,0x11d0u}){
            auto p=controlRead<t::TapeControlParameter>(*owner,offset);
            p.type=0;p.defaultValue=.375f;p.minimum=-.5f;p.maximum=.875f;p.skew=1.25f;
            p.opaque14=0x1234abcdu;p.callback=0x1122334455667788ull;p.owner=0x8877665544332211ull;
            p.target=.75f;p.flags=0x5a000000u;p.blocks=index?8:4;p.remaining=9;p.step=-.125f;p.current=index?.125f:.25f;
            controlWrite(*owner,offset,p);
            auto e=p;e.target=value(0x3f000001u);e.step=controlStepReference(e.target,p.current,p.blocks);
            e.current=forced?e.target:controlAdvanceReference(p.current,e.step);
            e.flags=forced?0x5a000000u:0x5a000001u;e.remaining=forced?0:p.blocks-1;expected[index++]=e;
        }
        Audio a;
        if(forced)check(invoke([&]{return owner->prepare(48000,s,Profile::experimentalMacPrimitives);}),"forced record transition rejected");
        else check(invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"hot record transition rejected");
        index=0;
        for(unsigned offset:{0xff8u,0x11d0u}){
            const auto p=controlRead<t::TapeControlParameter>(*owner,offset);
            check(image(p)==image(expected[index++]),"two-record transition/metadata byte footprint differs");
        }
        check(a.intact(),"record transition canary changed");
        const auto first=image(controlRead<t::TapeControlParameter>(*owner,0xff8));const auto second=image(controlRead<t::TapeControlParameter>(*owner,0x11d0));
        check(invoke([&]{owner->reset();return true;}),"reset wrapper failed");
        check(image(controlRead<t::TapeControlParameter>(*owner,0xff8))==first&&image(controlRead<t::TapeControlParameter>(*owner,0x11d0))==second,"numeric reset changed queued shape controls");
    }
}

void controllerTapTempoWowGain(){
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives}) {
        auto owner = std::make_unique<t::RecoveredTapeDelay>();
        auto controls = settings();
        controls.mode = 0;
        controls.syncMode = 2;
        controls.syncNote = 13;
        controls.tempo = 90.f;
        check(owner->prepare(48000,controls,profile),"Tape gain test prepare failed");
        Audio audio;
        check(invoke([&]{return owner->processBlock32Checked(audio.left.data(),audio.right.data());}),
              "Tape gain test could not settle the initial tempo");
        controls.tempo = 180.f;
        check(owner->setSettings(controls),"Tape gain test tempo was rejected");
        check(invoke([&]{return owner->processBlock32Checked(audio.left.data(),audio.right.data());}),
              "Tape gain test could not process the tempo change");
        const auto& model = owner->state().dsp.core.modulation.model;
        const bool mac = profile==Profile::experimentalMacPrimitives;
        check(word(model.shape)==(mac ? 0x3ced7312u : 0x3ced7300u),"Tape gain test received the wrong shape");
        check(word(model.wowGain)==(mac ? 0x40389467u : 0x40389468u),"Tape gain lost the profile's rounding");
        check(audio.intact(),"Tape gain test canary changed");
    }
}


// D2 tests: direct supplied scalars only. No Source descriptors or audio oracle.
struct HeadTimeReference {float q,first,inverse,factor,product,result;};
__attribute__((noinline)) HeadTimeReference headTimeReference(float time,float width,float ratio,float d){
    HeadTimeReference v{};const float one=1.f,upper=2500.f,negativeFive=-5.f,lower=16.f;
    asm volatile(
        "fsub %s0, %s10, %s7\n\tfmul %s1, %s8, %s6\n\t"
        "fsub %s2, %s10, %s9\n\tfmadd %s3, %s0, %s9, %s2\n\t"
        "fmul %s4, %s1, %s3\n\tfminnm %s4, %s4, %s11\n\t"
        "fadd %s4, %s4, %s12\n\tfmaxnm %s5, %s4, %s13"
        :"=&w"(v.q),"=&w"(v.first),"=&w"(v.inverse),"=&w"(v.factor),"=&w"(v.product),"=&w"(v.result)
        :"w"(time),"w"(width),"w"(ratio),"w"(d),"w"(one),"w"(upper),"w"(negativeFive),"w"(lower):"memory");
    return v;
}
__attribute__((noinline)) HeadTimeReference headTimePeReference(float time,float width,float ratio,float d){
    HeadTimeReference v{};const float one=1.f,upper=2500.f,negativeFive=-5.f,lower=16.f;
    asm volatile(
        "fsub %s0, %s10, %s7\n\tfmul %s3, %s0, %s9\n\t"
        "fsub %s2, %s10, %s9\n\tfadd %s3, %s3, %s2\n\t"
        "fmul %s1, %s3, %s6\n\tfmul %s4, %s1, %s8\n\t"
        "fminnm %s4, %s4, %s11\n\tfadd %s4, %s4, %s12\n\t"
        "fmaxnm %s5, %s4, %s13"
        :"=&w"(v.q),"=&w"(v.first),"=&w"(v.inverse),"=&w"(v.factor),"=&w"(v.product),"=&w"(v.result)
        :"w"(time),"w"(width),"w"(ratio),"w"(d),"w"(one),"w"(upper),"w"(negativeFive),"w"(lower):"memory");
    return v;
}
float checkedHeadScalar(float time,float width,float ratio,float d){
    struct Inputs {std::uint32_t before=0x12345678u;std::array<float,4> v;std::uint32_t after=0x87654321u;};
    const Inputs input{0x12345678u,{{time,width,ratio,d}},0x87654321u};const auto before=image(input);
    const auto expected=headTimeReference(time,width,ratio,d);float result=0.f;
    check(invoke([&]{result=t::recoveredMacTapeHeadTargetMilliseconds(input.v[0],input.v[1],input.v[2],input.v[3]);return true;}),"D2 scalar invocation failed");
    same(result,expected.result);unchanged(input,before);check(std::isfinite(result)&&result>=16.f&&result<=2495.f,"D2 clamp bounds differ");
    return result;
}
void controllerHeadTimeScalarNumeric(){
    struct Literal {std::uint32_t time,width,ratio,d,mac,pe;};
    constexpr Literal literals[]={
        {0x41800000u,0x00000000u,0x3f000000u,0x00000000u,0x41800000u,0x41800000u},
        {0x451c4000u,0x00000000u,0x40000000u,0x00000000u,0x451bf000u,0x451bf000u},
        {0x43c80000u,0x3dcccccdu,0x3f800000u,0x3cf5c28fu,0x43c4e667u,0x43c4e667u},
        {0x43610000u,0x3f19999au,0x3f28f5c3u,0x3f0ccccdu,0x42bcfd70u,0x42bcfd70u},
        {0x43aa0000u,0x3eaaaaabu,0x3f28f5c3u,0x3cf5c28fu,0x435927f0u,0x435927f0u},
        {0x43610000u,0x3e800000u,0x3f800000u,0x3cf5c28fu,0x435a5000u,0x435a5000u},
        {0x43c80000u,0x3f000000u,0x00000000u,0x3cf5c28fu,0x41800000u,0x41800000u},
        {0x43c80000u,0x3f800000u,0x3f800000u,0x3cf5c28fu,0x43bf8000u,0x43bf8000u},
        {0x43c80000u,0x3f800000u,0x3f800000u,0x3f800000u,0x41800000u,0x41800000u},
        {0x42000000u,0x33800000u,0x3f800000u,0x3f800001u,0x41d7ffffu,0x41d7fffeu},
        {0x43c80000u,0x3f800000u,0x3f28f5c3u,0x3e8a3d71u,0x433bb852u,0x433bb852u},
        {0x41ffffffu,0x3f800000u,0x3f800001u,0x34000000u,0x41d7fffeu,0x41d7ffffu},
    };
    static_assert(sizeof(literals)/sizeof(literals[0])==12);
    unsigned discriminants=0;
    for(const auto& v:literals){
        const float time=value(v.time),width=value(v.width),ratio=value(v.ratio),d=value(v.d);
        check(word(headTimeReference(time,width,ratio,d).result)==v.mac,"D2 Mac A64 oracle failed fixed literal");
        check(word(headTimePeReference(time,width,ratio,d).result)==v.pe,"D2 split A64 oracle failed fixed literal");
        check(word(checkedHeadScalar(time,width,ratio,d))==v.mac,"D2 scalar failed fixed literal");
        if(v.mac!=v.pe)++discriminants;
    }
    check(discriminants==2,"D2 two independent analytic discriminants lost");
    constexpr std::uint32_t timeWords[]={0x00000000u,0x80000000u,0x00000001u,0x80000001u,0x007fffffu,0x807fffffu,0x00800000u,0x80800000u,0x00800001u,0x41800000u,0x41a7ffffu,0x41a80000u,0x41ffffffu,0x42000000u,0x451c4000u,0x45800000u};
    constexpr std::uint32_t widthWords[]={0x00000000u,0x80000000u,0x00000001u,0x80000001u,0x007fffffu,0x807fffffu,0x00800000u,0x80800000u,0x33800000u,0x3f000000u,0x3f7fffffu,0x3f800000u,0x3f800001u,0x40000000u,0xbf800000u,0xc0000000u};
    constexpr std::uint32_t ratioWords[]={0x00000000u,0x80000000u,0x00000001u,0x80000001u,0x007fffffu,0x807fffffu,0x00800000u,0x80800000u,0x3f000000u,0xbf000000u,0x3f7fffffu,0x3f800000u,0x3f800001u,0x40000000u,0xc0000000u,0x41800000u};
    constexpr std::uint32_t dWords[]={0x00000000u,0x80000000u,0x00000001u,0x80000001u,0x007fffffu,0x807fffffu,0x00800000u,0x80800000u,0x33800000u,0x3f000000u,0x3f7fffffu,0x3f800000u,0x3f800001u,0x40000000u,0xbf800000u,0xc0000000u};
    // Fixed4096 finite tuples per mode; no search,filter,normal-only model or
    // cross-mode equality assertion. The Root-reviewed A64 is the oracle.
    for(unsigned i=0;i<16;++i)for(unsigned j=0;j<16;++j)for(unsigned k=0;k<16;++k)
        (void)checkedHeadScalar(value(timeWords[i]),value(widthWords[j]),value(ratioWords[k]),value(dWords[(i+3*j+5*k)&15u]));
    for(const auto x:{0x41a7ffffu,0x41a80000u,0x41a80001u,0x451c3fffu,0x451c4000u,0x451c4001u})
        (void)checkedHeadScalar(value(x),0.f,1.f,0.f);
    same(checkedHeadScalar(21.f,0.f,1.f,0.f),16.f);
    same(checkedHeadScalar(2500.f,0.f,1.f,0.f),2495.f);
    const bool flush=(fpcr()&(std::uint64_t{1}<<24))!=0;
    // Synthetic d=2^-127 is flushed only under FZ1; outputs MUST differ by mode.
    check(word(checkedHeadScalar(32.f,value(0xfe800000u),1.f,value(0x00400000u)))==
          (flush?0x41d80000u:0x422c0000u),"D2 per-mode subnormal input witness differs");
    // This p is tiny before rounding. Only the A64 oracle exposes that stage:
    // floor16 masks it in the returned scalar. Compiled helper proof is needed.
    const auto tiny=headTimeReference(value(0x00800000u),0.f,value(0x3f7fffffu),0.f);
    check(word(tiny.first)==(flush?0u:0x00800000u),"D2 oracle tiny-before-rounding stage differs");
    same(checkedHeadScalar(value(0x00800000u),0.f,value(0x3f7fffffu),0.f),16.f);
}
void headTargets(const t::RecoveredTapeDelay& owner,Profile profile,bool currentToo){
    const auto snapshot=image(owner.state());const auto& c=owner.state().dsp.core;
    const auto mode=controlRead<std::int32_t>(owner,0x53c);check(mode>=0&&mode<4,"D2 OWN mode invalid");
    const float width=controlRead<float>(owner,0x384);
    const float time=controlRead<float>(owner,controlRead<std::int32_t>(owner,0x38c)==0?0x394:0x3a4);
    const auto& rows=t::recoveredTapeMode(static_cast<unsigned>(mode));
    for(unsigned i=0;i<4;++i){
        const auto& p=rows[i];const float expected=profile==Profile::experimentalMacPrimitives?
            headTimeReference(time,width,p.timeRatio,p.timeWidthOffset).result:
            headTimePeReference(time,width,p.timeRatio,p.timeWidthOffset).result;
        same(c.readers[i]->targetMilliseconds,expected);
        if(currentToo)same(c.readers[i]->currentMilliseconds,expected);
    }
    unchanged(owner.state(),snapshot);
}
void controllerHeadTimeOwnerRoutes(){
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives}){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.timeMilliseconds=225.f;s.width=.1f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D2 initial owner prepare rejected");headTargets(*owner,profile,true);
        for(unsigned mode=0;mode<4;++mode)for(const float width:{0.f,.1f,.6f,1.f}){
            s.mode=mode;s.width=width;s.timeMilliseconds=225.f;
            check(invoke([&]{return owner->prepare(48000,s,profile);}),"D2 reused prepare rejected");headTargets(*owner,profile,true);
            s.timeMilliseconds=340.f;check(invoke([&]{return owner->setSettings(s);}),"D2 hot settings rejected");
            Audio a;check(invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"D2 hot owner rejected");headTargets(*owner,profile,false);check(a.intact(),"D2 hot audio canary changed");
            check(invoke([&]{return owner->resetForSettings(s);}),"D2 resetForSettings rejected");headTargets(*owner,profile,true);
            check(invoke([&]{return owner->reinitializeForSettings(s);}),"D2 reinitializeForSettings rejected");headTargets(*owner,profile,true);
            std::array<std::uint32_t,4> targets{};for(unsigned j=0;j<4;++j)targets[j]=word(Access::core(*owner).readers[j]->targetMilliseconds);
            check(invoke([&]{owner->reset();return true;}),"D2 reset wrapper failed");
            for(unsigned j=0;j<4;++j)check(word(Access::core(*owner).readers[j]->targetMilliseconds)==targets[j],"D2 reset became a scalar updater");
        }
        const auto other=profile==Profile::windowsPe?Profile::experimentalMacPrimitives:Profile::windowsPe;
        check(invoke([&]{return owner->prepare(48000,s,other);}),"D2 requested profile change rejected");headTargets(*owner,other,true);
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D2 requested profile return rejected");headTargets(*owner,profile,true);
    }
}
// A deliberate existing input-band refusal stops before the readers execute.
// This isolates only the updater's OWN target/current write footprint; it
// does not claim Source flags,offsets,reader subset or fault chronology.
void controllerHeadTimeFootprints(){
    for(unsigned trigger=0;trigger<4;++trigger)for(const bool snap:{false,true}){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.timeMilliseconds=225.f;s.width=.1f;
        check(invoke([&]{return owner->prepare(48000,s,Profile::experimentalMacPrimitives);}),"D2 footprint setup rejected");
        controlWrite(*owner,0x388,std::uint8_t{0});
        controlWrite(*owner,0x538,controlRead<std::int32_t>(*owner,0x53c));
        controlWrite(*owner,0x380,controlRead<float>(*owner,0x384));
        controlWrite(*owner,0x31a8,std::uint8_t(snap));
        if(trigger==1)controlWrite(*owner,0x388,std::uint8_t{1});
        if(trigger==2)controlWrite(*owner,0x380,-.5f);
        if(trigger==3)controlWrite(*owner,0x538,std::int32_t{-1});
        const auto& rows=t::recoveredTapeMode(static_cast<unsigned>(controlRead<std::int32_t>(*owner,0x53c)));
        using ReaderImage=decltype(image(*Access::core(*owner).readers[0]));
        std::array<ReaderImage,4> expected{};
        for(unsigned j=0;j<4;++j){
            auto& reader=*Access::core(*owner).readers[j];reader.targetMilliseconds=77.f+float(j);reader.currentMilliseconds=40.f+float(j);
            expected[j]=image(reader);
            if(trigger){
                const float desired=headTimeReference(225.f,controlRead<float>(*owner,0x384),rows[j].timeRatio,rows[j].timeWidthOffset).result;
                std::memcpy(expected[j].data()+offsetof(t::TapeFractionalReader,targetMilliseconds),&desired,sizeof(desired));
                if(snap)std::memcpy(expected[j].data()+offsetof(t::TapeFractionalReader,currentMilliseconds),&desired,sizeof(desired));
            }
        }
        Access::object(*owner).dsp.inputFilters.bands[0].filter.coefficients[0]=std::numeric_limits<float>::quiet_NaN();
        Audio a;check(!invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"D2 footprint did not stop at existing physical refusal");
        for(unsigned j=0;j<4;++j)check(image(*Access::core(*owner).readers[j])==expected[j],"D2 reader target/current footprint differs");
        check(owner->processingRequiresExplicitPrepare()&&a.intact(),"D2 physical refusal latch/canary differs");
        const auto context=image(Access::context(*owner));
        check(invoke([&]{owner->reset();return true;}),"D2 rejected reset wrapper failed");unchanged(Access::context(*owner),context);
        check(invoke([&]{return owner->reinitializeForSettings(s);}),"D2 rejected numeric reinit rejected");unchanged(Access::context(*owner),context);
        check(owner->processingRequiresExplicitPrepare(),"D2 numeric reinit silently revalidated context");
        check(invoke([&]{return owner->resetForSettings(s);}),"D2 declared resetForSettings did not recover");
        check(!owner->processingRequiresExplicitPrepare(),"D2 declared recovery kept rejected context");headTargets(*owner,Profile::experimentalMacPrimitives,true);
    }
}
void controllerHeadTimeNativeRoutes(){
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives}){
        auto p=parameters(profile);p.tapeDelay.timeMilliseconds=225.f;p.tapeDelay.width=.1f;
        auto path=std::make_unique<dsp::NativeSignalPath>();path->prepare(48000,p);
        check(path->tapeProcessingProfileSupported(),"D2 Native profile rejected");headTargets(Native::owner(*path),profile,true);
        auto adapter=std::make_unique<dsp::NativeAudioAdapter>();const auto initialFPCR=fpcr();
        check(adapter->prepare(48000,p),"D2 initial Adapter prepare rejected");check(fpcr()==initialFPCR,"D2 initial Adapter prepare changed FPCR");
        headTargets(Native::owner(Native::path(*adapter)),profile,true);
        // Match the admitted fixture boundary: whole-graph initial prepare is
        // outside the allocation claim; identical reused prepare is controlled.
        check(invoke([&]{return adapter->prepare(48000,p);}),"D2 reused Adapter prepare rejected");headTargets(Native::owner(Native::path(*adapter)),profile,true);
        p.tapeDelay.timeMilliseconds=340.f;p.tapeDelay.width=.6f;
        check(invoke([&]{path->setParameters(p);return true;}),"D2 Native snapshot failed");
        Audio a;check(invoke([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"D2 Native hot failed");headTargets(Native::owner(*path),profile,false);check(a.intact(),"D2 Native hot canary changed");
        check(invoke([&]{adapter->setParameters(p);return true;}),"D2 Adapter snapshot failed");
        check(invoke([&]{Native::quantum(*adapter);return true;}),"D2 Adapter quantum failed");
        check(adapter->supported()&&!Native::rejected(*adapter),"D2 Adapter hot rejected");headTargets(Native::owner(Native::path(*adapter)),profile,false);
        const auto other=profile==Profile::windowsPe?Profile::experimentalMacPrimitives:Profile::windowsPe;
        p.tapeProcessingProfile=other;
        // Declared prepare chooses requested profile,never the previous epoch.
        check(invoke([&]{path->prepare(48000,p);return true;}),"D2 Native requested prepare failed");headTargets(Native::owner(*path),other,true);
        check(invoke([&]{return adapter->prepare(48000,p);}),"D2 Adapter requested prepare failed");headTargets(Native::owner(Native::path(*adapter)),other,true);
    }
}


// D3: independent two-instruction references on supplied scalars. No Source IO.
struct SyncTimeReference {float first,result;};
__attribute__((noinline)) SyncTimeReference syncTimeReference(float ratio,float tempo){
    SyncTimeReference v{};const float minute=value(0x476a6000u);
    asm volatile("fmul %s0, %s2, %s4\n\tfdiv %s1, %s0, %s3"
        :"=&w"(v.first),"=&w"(v.result):"w"(ratio),"w"(tempo),"w"(minute):"memory");
    return v;
}
__attribute__((noinline)) SyncTimeReference syncTimePeReference(float ratio,float tempo){
    SyncTimeReference v{};const float minute=value(0x476a6000u);
    asm volatile("fdiv %s0, %s4, %s3\n\tfmul %s1, %s0, %s2"
        :"=&w"(v.first),"=&w"(v.result):"w"(ratio),"w"(tempo),"w"(minute):"memory");
    return v;
}
float checkedSyncScalar(float ratio,float tempo){
    struct Inputs {std::uint32_t before;std::array<float,2> args;std::uint32_t after;};
    const Inputs input{0x13579bdfu,{{ratio,tempo}},0x2468ace0u};const auto saved=image(input);
    const auto expected=syncTimeReference(ratio,tempo);float result=0;
    check(invoke([&]{result=t::recoveredMacTapeSyncTimeMilliseconds(input.args[0],input.args[1]);return true;}),"D3 scalar call failed");
    same(result,expected.result);unchanged(input,saved);
    check(std::isfinite(result)&&result>=0.f&&result<=9000.f,"D3 finite sync bounds differ");
    return result;
}
void controllerSyncTimeNumeric(){
    struct Literal {std::uint32_t ratio,tempo,product[2],mac[2],division[2],pe[2];};
    constexpr Literal literals[]={
        {0x3eaaaaabu,0x42f00000u,{0x469c4000u,0x469c4000u},{0x4326aaabu,0x4326aaabu},{0x43fa0000u,0x43fa0000u},{0x4326aaabu,0x4326aaabu}},
        {0x3f2aaaabu,0x42f60000u,{0x471c4000u,0x471c4000u},{0x43a29a04u,0x43a29a04u},{0x43f3e706u,0x43f3e706u},{0x43a29a04u,0x43a29a04u}},
        {0x3faaaaabu,0x43110000u,{0x479c4000u,0x479c4000u},{0x4409ee58u,0x4409ee58u},{0x43cee584u,0x43cee584u},{0x4409ee58u,0x4409ee58u}},
        {0x3d2aaaabu,0x43090000u,{0x451c4000u,0x451c4000u},{0x4191fc43u,0x4191fc43u},{0x43dafa65u,0x43dafa65u},{0x4191fc44u,0x4191fc44u}},
        {0x3f800000u,0x42f00000u,{0x476a6000u,0x476a6000u},{0x43fa0000u,0x43fa0000u},{0x43fa0000u,0x43fa0000u},{0x43fa0000u,0x43fa0000u}},
        {0x40c00000u,0x43700000u,{0x48afc800u,0x48afc800u},{0x44bb8000u,0x44bb8000u},{0x437a0000u,0x437a0000u},{0x44bb8000u,0x44bb8000u}},
        {0x3fc00000u,0x43480000u,{0x47afc800u,0x47afc800u},{0x43e10000u,0x43e10000u},{0x43960000u,0x43960000u},{0x43e10000u,0x43e10000u}},
        {0x3f000000u,0x42200000u,{0x46ea6000u,0x46ea6000u},{0x443b8000u,0x443b8000u},{0x44bb8000u,0x44bb8000u},{0x443b8000u,0x443b8000u}},
        {0x3d800000u,0x43700000u,{0x456a6000u,0x456a6000u},{0x417a0000u,0x417a0000u},{0x437a0000u,0x437a0000u},{0x417a0000u,0x417a0000u}},
        {0x00000001u,0x42f00000u,{0x0000ea60u,0x00000000u},{0x000001f4u,0x00000000u},{0x43fa0000u,0x43fa0000u},{0x000001f4u,0x00000000u}},
        {0x00800000u,0x42f00000u,{0x086a6000u,0x086a6000u},{0x04fa0000u,0x04fa0000u},{0x43fa0000u,0x43fa0000u},{0x04fa0000u,0x04fa0000u}},
        {0x007fffffu,0x42f00000u,{0x086a5ffeu,0x00000000u},{0x04f9fffeu,0x00000000u},{0x43fa0000u,0x43fa0000u},{0x04f9fffeu,0x00000000u}},
        {0x0000008bu,0x42f00000u,{0x007f4220u,0x00000000u},{0x00010f7cu,0x00000000u},{0x43fa0000u,0x43fa0000u},{0x00010f7cu,0x00000000u}},
        {0x0000008cu,0x42f00000u,{0x00802c80u,0x00000000u},{0x00011170u,0x00000000u},{0x43fa0000u,0x43fa0000u},{0x00011170u,0x00000000u}},
        {0x00000000u,0x42f00000u,{0x00000000u,0x00000000u},{0x00000000u,0x00000000u},{0x43fa0000u,0x43fa0000u},{0x00000000u,0x00000000u}},
        {0x80000000u,0x42f00000u,{0x80000000u,0x80000000u},{0x80000000u,0x80000000u},{0x43fa0000u,0x43fa0000u},{0x80000000u,0x80000000u}},
    };
    static_assert(sizeof(literals)/sizeof(literals[0])==16);
    const unsigned mode=fpcr()==0?0u:1u;unsigned discriminants=0;
    for(const auto& v:literals){
        const float ratio=value(v.ratio),tempo=value(v.tempo);
        const auto mac=syncTimeReference(ratio,tempo),pe=syncTimePeReference(ratio,tempo);
        check(word(mac.first)==v.product[mode]&&word(mac.result)==v.mac[mode],"D3 Mac oracle failed fixed words");
        check(word(pe.first)==v.division[mode]&&word(pe.result)==v.pe[mode],"D3 PE oracle failed fixed words");
        check(word(checkedSyncScalar(ratio,tempo))==v.mac[mode],"D3 helper failed fixed words");
        if(v.mac[mode]!=v.pe[mode])++discriminants;
    }
    check(discriminants==1,"D3 one fixed association discriminant lost");
    constexpr std::uint32_t ratios[]={0x3d2aaaabu,0x3d800000u,0x3daaaaabu,0x3dc00000u,0x3e000000u,0x3e2aaaabu,0x3e400000u,0x3e800000u,0x3eaaaaabu,0x3ec00000u,0x3f000000u,0x3f2aaaabu,0x3f400000u,0x3f800000u,0x3faaaaabu,0x3fc00000u,0x40000000u,0x402aaaabu,0x40400000u,0x40800000u,0x40c00000u};
    constexpr std::uint32_t tempos[]={0x42200000u,0x42200001u,0x426fffffu,0x42700000u,0x42700001u,0x42efffffu,0x42f00000u,0x42f00001u,0x4308ffffu,0x43090000u,0x43090001u,0x4333ffffu,0x43340000u,0x43340001u,0x4347ffffu,0x43480000u,0x43480001u,0x436fffffu,0x43700000u};
    static_assert(sizeof(ratios)/sizeof(ratios[0])==21&&sizeof(tempos)/sizeof(tempos[0])==19);
    for(unsigned note=0;note<21;++note)check(word(t::recoveredTapeSyncRatio(note))==ratios[note],"D3 OWN21 table changed");
    // All399 predetermined pairs per mode. Endpoints use inward neighbours.
    for(const auto ratio:ratios)for(const auto tempo:tempos)
        (void)checkedSyncScalar(value(ratio),value(tempo));
}
float syncCacheExpected(Profile profile,unsigned note,float tempo){
    check(note<21&&tempo>=40.f&&tempo<=240.f,"D3 fixture oracle outside qualified domain");
    const float ratio=t::recoveredTapeSyncRatio(note);
    return profile==Profile::experimentalMacPrimitives?syncTimeReference(ratio,tempo).result:syncTimePeReference(ratio,tempo).result;
}
void syncCacheRecords(const t::RecoveredTapeDelay& owner,Profile profile){
    const auto note=controlRead<std::int32_t>(owner,0x390);
    check(note>=0&&note<21,"D3 OWN note invalid");
    const auto sync=controlRead<std::int32_t>(owner,0x38c);
    const float tempo=controlRead<float>(owner,sync==1?0x39c:0x3a0);
    same(controlRead<float>(owner,0x3a4),syncCacheExpected(profile,static_cast<unsigned>(note),tempo));
    check(controlRead<std::uint8_t>(owner,0x388)==0,"D3 eligible conversion left dirty flag");
}
void syncOwnerTick(t::RecoveredTapeDelay& owner){
    Audio a;check(invoke([&]{return owner.processBlock32Checked(a.left.data(),a.right.data());}),"D3 OWN hot tick rejected");
    check(a.intact(),"D3 OWN tick canary changed");
}
void syncColdPending(const t::RecoveredTapeDelay& owner){
    // OWN initializeCold zeroes this cache and changes mode: conversion waits.
    same(controlRead<float>(owner,0x3a4),0.f);
    check(controlRead<std::uint8_t>(owner,0x388)!=0,"D3 cold pending conversion lost");
}
void controllerSyncTimeOwnerRoutes(){
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives})for(unsigned sync=0;sync<3;++sync){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();
        s.mode=0;s.syncMode=sync;s.syncNote=0;s.tempo=137.f;s.timeMilliseconds=225.f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D3 initial OWN prepare rejected");
        syncColdPending(*owner);syncOwnerTick(*owner);syncCacheRecords(*owner,profile);
        check(word(controlRead<float>(*owner,0x3a4))==(profile==Profile::experimentalMacPrimitives?0x4191fc43u:0x4191fc44u),"D3 direct R3a4 discriminant missing");
        s.tempo=180.f;s.timeMilliseconds=340.f;
        check(invoke([&]{return owner->setSettings(s);}),"D3 hot settings rejected");
        syncOwnerTick(*owner);syncCacheRecords(*owner,profile);
        s.tempo=120.f;s.timeMilliseconds=225.f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D3 reused OWN prepare rejected");syncCacheRecords(*owner,profile);
        s.tempo=200.f;s.timeMilliseconds=340.f;
        check(invoke([&]{return owner->resetForSettings(s);}),"D3 resetForSettings rejected");syncCacheRecords(*owner,profile);
        check(invoke([&]{return owner->reinitializeForSettings(s);}),"D3 numeric reinit rejected");
        syncColdPending(*owner);syncOwnerTick(*owner);syncCacheRecords(*owner,profile);
        const auto cached=word(controlRead<float>(*owner,0x3a4));const auto dirty=controlRead<std::uint8_t>(*owner,0x388);
        check(invoke([&]{owner->reset();return true;}),"D3 reset wrapper failed");
        check(word(controlRead<float>(*owner,0x3a4))==cached&&controlRead<std::uint8_t>(*owner,0x388)==dirty,"D3 reset changed cache/dirty policy");
        const auto other=profile==Profile::windowsPe?Profile::experimentalMacPrimitives:Profile::windowsPe;
        s.tempo=137.f;s.timeMilliseconds=225.f;
        check(invoke([&]{return owner->setHostTempo(137.f);}),"D3 declared host tempo rejected");
        check(invoke([&]{return owner->prepare(48000,s,other);}),"D3 requested profile prepare rejected");syncCacheRecords(*owner,other);
        s.timeMilliseconds=340.f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D3 requested profile return rejected");syncCacheRecords(*owner,profile);
    }
    // Legacy public updater remains PE even on an owner with a Mac context.
    auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.mode=0;s.syncMode=1;s.syncNote=0;s.tempo=137.f;
    check(owner->prepare(48000,s,Profile::experimentalMacPrimitives),"D3 legacy setup rejected");syncOwnerTick(*owner);
    controlWrite(*owner,0x388,std::uint8_t{1});controlWrite(*owner,0x3a4,777.25f);
    check(invoke([&]{t::updateRecoveredTapeController(Access::object(*owner),true);return true;}),"D3 legacy updater failed");
    check(word(controlRead<float>(*owner,0x3a4))==0x4191fc44u&&owner->processingProfile()==Profile::experimentalMacPrimitives,"D3 legacy updater switched its PE scalar policy");
}
void controllerSyncTimeCallerBranches(){
    struct Selected {std::uint32_t word;bool qualified;};
    constexpr Selected selected[]={{0x43090000u,true},{0x00000000u,false},{0x80000000u,false},{0xbf800000u,false}};
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives})for(unsigned sync=0;sync<3;++sync)
    for(const bool dirty:{false,true})for(const bool changed:{false,true})for(const auto selectedTempo:selected){
        auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.mode=0;s.syncMode=sync;s.syncNote=0;s.tempo=137.f;s.timeMilliseconds=225.f;
        check(invoke([&]{return owner->prepare(48000,s,profile);}),"D3 caller setup rejected");
        const float host=sync==1?value(selectedTempo.word):200.f,user=sync==1?200.f:value(selectedTempo.word);
        controlWrite(*owner,0x39c,host);controlWrite(*owner,0x3a0,user);controlWrite(*owner,0x3a4,777.25f);
        controlWrite(*owner,0x388,std::uint8_t(dirty));
        controlWrite(*owner,0x538,changed?std::int32_t{-1}:controlRead<std::int32_t>(*owner,0x53c));
        // Nonpositive selected values exercise only caller skip, never helper/oracle.
        float expected=777.25f;
        if(dirty&&!changed&&selectedTempo.qualified)expected=syncCacheExpected(profile,0,value(selectedTempo.word));
        syncOwnerTick(*owner);same(controlRead<float>(*owner,0x3a4),expected);
        check(controlRead<std::uint8_t>(*owner,0x388)==std::uint8_t(dirty&&changed),"D3 dirty/mode pending cadence differs");
        same(controlRead<float>(*owner,0x39c),host);same(controlRead<float>(*owner,0x3a0),user);
        if(changed){
            if(dirty&&selectedTempo.qualified)expected=syncCacheExpected(profile,0,value(selectedTempo.word));
            syncOwnerTick(*owner);same(controlRead<float>(*owner,0x3a4),expected);
            check(controlRead<std::uint8_t>(*owner,0x388)==0,"D3 pending mode conversion not consumed on next eligible tick");
        }
        check(!owner->processingRequiresExplicitPrepare(),"D3 caller branch created new rejection");
    }
}
void syncNativeTick(dsp::NativeSignalPath& path){
    Audio a;check(invoke([&]{return path.processStereoBlock32(a.left.data(),a.right.data());}),"D3 Native hot tick rejected");check(a.intact(),"D3 Native tick canary changed");
}
void syncAdapterTick(dsp::NativeAudioAdapter& adapter){
    check(invoke([&]{Native::quantum(adapter);return true;}),"D3 Adapter quantum call failed");
    check(adapter.supported()&&!Native::rejected(adapter),"D3 Adapter graph rejected");
}
void controllerSyncTimeNativeRoutes(){
    for(const auto profile:{Profile::windowsPe,Profile::experimentalMacPrimitives})for(unsigned sync:{1u,2u}){
        auto p=parameters(profile);p.tapeDelay.mode=0;p.tapeDelay.syncMode=sync;p.tapeDelay.syncNote=0;p.tapeDelay.tempo=137.f;p.tapeDelay.timeMilliseconds=225.f;p.metronomeBpm=137.;
        // Whole-graph initial setup is outside the existing noalloc boundary.
        auto path=std::make_unique<dsp::NativeSignalPath>();const auto initialFP=fpcr();path->prepare(48000,p);check(fpcr()==initialFP&&path->tapeProcessingProfileSupported(),"D3 initial Native prepare failed/changedFP");
        syncNativeTick(*path);syncCacheRecords(Native::owner(*path),profile);
        auto adapter=std::make_unique<dsp::NativeAudioAdapter>();check(adapter->prepare(48000,p)&&fpcr()==initialFP,"D3 initial Adapter prepare failed/changedFP");
        syncAdapterTick(*adapter);syncCacheRecords(Native::owner(Native::path(*adapter)),profile);
        p.tapeDelay.tempo=200.f;p.metronomeBpm=180.;
        check(invoke([&]{path->setParameters(p);return true;}),"D3 Native snapshot failed");syncNativeTick(*path);syncCacheRecords(Native::owner(*path),profile);
        check(invoke([&]{adapter->setParameters(p);return true;}),"D3 Adapter snapshot failed");syncAdapterTick(*adapter);syncCacheRecords(Native::owner(Native::path(*adapter)),profile);
        const auto other=profile==Profile::windowsPe?Profile::experimentalMacPrimitives:Profile::windowsPe;
        p.tapeProcessingProfile=other;p.tapeDelay.tempo=137.f;p.metronomeBpm=137.;p.tapeDelay.timeMilliseconds=340.f;
        check(invoke([&]{path->prepare(48000,p);return true;}),"D3 declared Native profile prepare failed");
        // Host tempo is delivered after owner prepare; consume any pending tick.
        syncNativeTick(*path);syncCacheRecords(Native::owner(*path),other);
        check(invoke([&]{return adapter->prepare(48000,p);}),"D3 declared Adapter profile prepare failed");
        syncAdapterTick(*adapter);syncCacheRecords(Native::owner(Native::path(*adapter)),other);
    }
}

void actualCoreSlots(){
    const auto s=settings();
    for(unsigned selected=0;selected<2;++selected){auto owner=std::make_unique<t::RecoveredTapeDelay>();check(invoke([&]{return owner->prepare(48000,s,Profile::experimentalMacPrimitives);}),"coreband owner prepare rejected");auto& core=Access::core(*owner);auto& context=Access::context(*owner);const auto cursor=core.ring.writeIndex;core.filters.bands[selected].filter.coefficients[0]=std::numeric_limits<float>::quiet_NaN();const auto history=core.filters.bands[selected].filter.history;Audio a;
        check(!invoke([&]{return t::processTapeCoreBlock32(a.left.data(),a.right.data(),core,Access::arena(*owner),context);}),"actual core omitted selectedMac band");check(context.requiresPrepare&&!context.valid,"coreband false not latched");check(core.ring.writeIndex==cursor,"failed band reached echo write");same(core.filters.bands[selected].filter.history,history);check(a.intact(),"coreband canary changed");}
    for(unsigned head=0;head<4;++head)for(bool nullReader:{false,true}){auto owner=std::make_unique<t::RecoveredTapeDelay>();check(owner->prepare(48000,s,Profile::experimentalMacPrimitives),"head owner prepare rejected");auto& core=Access::core(*owner);const auto cursor=core.ring.writeIndex;if(nullReader)core.readers[head]=nullptr;else core.readers[head]->sampleRate=0.f;Audio a;
        check(!invoke([&]{return t::processTapeCoreBlock32(a.left.data(),a.right.data(),core,Access::arena(*owner),Access::context(*owner));}),"actual core omitted selectedMac reader");check(owner->processingRequiresExplicitPrepare(),"head false not latched");check(core.ring.writeIndex==cursor+32,"head test did not reach actual headloop");check(a.intact(),"head canary changed");}
}
void legacyVoidAndChecked(){
    static_assert(std::is_same_v<decltype(std::declval<t::RecoveredTapeDelay&>().processBlock32(nullptr,nullptr)),void>);
    auto legacy=std::make_unique<t::RecoveredTapeDelay>();auto checked=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();
    check(invoke([&]{return legacy->prepare(48000,s);})&&invoke([&]{return checked->prepare(48000,s,Profile::windowsPe);}),"PE owner prepare changed");
    check(legacy->processingProfile()==Profile::windowsPe,"twoarg prepare changed profile");
    for(unsigned block=0;block<4;++block){Audio a,b;fill(a,block);b=a;
        const auto n=tape_integration_alloc::calls.load(),environment=fpcr();legacy->processBlock32(a.left.data(),a.right.data());check(tape_integration_alloc::calls.load()==n&&fpcr()==environment,"legacy void wrapper allocated/changedFP");
        check(invoke([&]{return checked->processBlock32Checked(b.left.data(),b.right.data());}),"PE checkedroute rejected");same(a.left,b.left);same(a.right,b.right);samePEObservables(*legacy,*checked);check(a.intact()&&b.intact(),"PE audio canary changed");
    }
    const auto state=image(legacy->state());auto invalid=s;invalid.mode=99;
    check(!legacy->prepare(48000,invalid),"PE invalidprepare accepted");unchanged(legacy->state(),state);check(!legacy->processingRequiresExplicitPrepare(),"PE invalidsettings created experimental latch");
    check(invoke([&]{return legacy->setSettings(s);}),"PE later settings stopped recovering");
    Audio a;legacy->processBlock32(a.left.data(),a.right.data());check(!legacy->processingRequiresExplicitPrepare(),"ignored-return control gained latch");
    auto differentRate=std::make_unique<t::RecoveredTapeDelay>();check(differentRate->prepare(44100,s),"legacyPE rate domain changed");
}
void ownerStatusAndNativeSection(){
    auto owner=std::make_unique<t::RecoveredTapeDelay>();auto s=settings();s.active=false;
    check(owner->prepare(48000,s,Profile::experimentalMacPrimitives),"checked owner prepare rejected");Access::core(*owner).gate.fastCoefficient=std::numeric_limits<float>::quiet_NaN();Audio a;
    check(!invoke([&]{return owner->processBlock32Checked(a.left.data(),a.right.data());}),"owner lost Delay/Core gatefalse");check(owner->processingRequiresExplicitPrepare(),"owner gatefalse not latched");
    const auto frozen=image(owner->state());const auto before=a;
    owner->processBlock32(a.left.data(),a.right.data());unchanged(owner->state(),frozen);same(a.left,before.left);same(a.right,before.right);check(owner->processingRequiresExplicitPrepare(),"void wrapper cleared rejected epoch");
    auto path=std::make_unique<dsp::NativeSignalPath>();auto p=parameters(Profile::experimentalMacPrimitives);p.tapeDelay.active=false;p.postEffectsEnabled=false;path->prepare(48000,p);check(path->tapeProcessingProfileSupported(),"Native did not prepare Tape profile");
    Access::core(Native::owner(*path)).gate.fastCoefficient=std::numeric_limits<float>::quiet_NaN();const auto idle=image(Native::owner(*path).state());
    check(invoke([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"disabled section ran Tape");unchanged(Native::owner(*path).state(),idle);
    p.postEffectsEnabled=true;path->setParameters(p);
    check(!invoke([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"Native ignored Tape checkedfalse/inactive tail");check(path->tapeRequiresExplicitPrepare(),"Native lost Tape epoch latch");
}
void runtimeLatchRecovery(){
    auto path=std::make_unique<dsp::NativeSignalPath>();auto p=parameters(Profile::experimentalMacPrimitives);path->prepare(48000,p);check(path->tapeProcessingProfileSupported(),"Native Macprofile prepare rejected");Audio a;
    {FpScope unsupported(std::uint64_t{1}<<22);check(!invoke([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"Native unsupported TapeFP did not reject");}
    check(path->tapeRequiresExplicitPrepare(),"runtime rejection was not Tape-specific");const auto frozen=image(Native::owner(*path).state());
    auto snapshot=p;snapshot.inputDecibels=1.f;path->setParameters(snapshot);unchanged(Native::owner(*path).state(),frozen);check(path->parameters().inputDecibels==p.inputDecibels,"latched snapshot mutated graph controls");
    snapshot=p;snapshot.amplifierProfile=dsp::NativeAmpProfile::macArm64;path->setParameters(snapshot);check(path->parameters().amplifierProfile==p.amplifierProfile,"other profile auto-prepare escaped Tape latch");unchanged(Native::owner(*path).state(),frozen);
    path->recoverFromNonFinite();unchanged(Native::owner(*path).state(),frozen);check(path->tapeRequiresExplicitPrepare(),"NaN recovery cleared Tape epoch");
    path->prepare(48000,p);check(path->tapeProcessingProfileSupported()&&!path->tapeRequiresExplicitPrepare(),"declared Nativeprepare could not recover");a={};check(invoke([&]{return path->processStereoBlock32(a.left.data(),a.right.data());}),"declared Nativeprepare did not accept nextquantum");
    // Profile selection itself requires the same declared boundary.
    auto changed=p;changed.tapeProcessingProfile=Profile::windowsPe;path->setParameters(changed);check(path->tapeRequiresExplicitPrepare(),"Mac->PE snapshot silently fell back");path->prepare(48000,changed);check(path->tapeProcessingProfileSupported(),"declared PEprepare did not recover");
    path->setParameters(p);check(path->tapeRequiresExplicitPrepare(),"PE->Mac snapshot silently switched");path->prepare(48000,p);check(path->tapeProcessingProfileSupported(),"declared Macprepare did not recover selection");
}
void adapterRecovery(Profile profile){
    auto adapter=std::make_unique<dsp::NativeAudioAdapter>();auto p=parameters(profile);check(adapter->prepare(48000,p),"adapter initial prepare rejected");auto& path=Native::path(*adapter);
    const auto from0=image(Native::from(*adapter,0)),from1=image(Native::from(*adapter,1));const auto queued=Native::queued(*adapter);
    if(profile==Profile::experimentalMacPrimitives){FpScope unsupported(std::uint64_t{1}<<22);Native::quantum(*adapter);}
    else{auto invalid=p;invalid.tapeDelay.mode=99;path.setParameters(invalid);Native::quantum(*adapter);}
    check(Native::rejected(*adapter)&&adapter->graphRejectedBlocks()==1,"adapter did not retain falsegraph quantum");unchanged(Native::from(*adapter,0),from0);unchanged(Native::from(*adapter,1),from1);check(Native::queued(*adapter)==queued,"rejected quantum appendedFIFO");
    if(profile==Profile::windowsPe){check(!path.tapeRequiresExplicitPrepare(),"PE delayValid failure acquired new latch");path.setParameters(p);check(!path.tapeRequiresExplicitPrepare(),"PE normal snapshot recovery blocked");}
    else{auto ordinary=p;ordinary.inputDecibels=1;adapter->setParameters(ordinary);check(Native::pending(*adapter)&&path.tapeRequiresExplicitPrepare(),"ordinary adapter snapshot cleared Tape latch");}
    // This is the already admitted declared prepare branch. rateValid stays
    // true after runtime graph rejection; no global/Tape guard may block it.
    auto resampling=p;resampling.resamplingProfile=dsp::NativeResamplingProfile::macArm64;adapter->setParameters(resampling);
    check(adapter->supported()&&!Native::rejected(*adapter)&&!path.tapeRequiresExplicitPrepare(),"resampling declaredprepare was globally blocked");check(Native::parameters(*adapter).resamplingProfile==dsp::NativeResamplingProfile::macArm64,"resampling snapshot not committed");
    Native::quantum(*adapter);check(adapter->graphRejectedBlocks()==0&&adapter->supported(),"recovered adapter rejected validquantum");
    check(adapter->prepare(48000,p)&&!path.tapeRequiresExplicitPrepare(),"explicit Adapterprepare did not recover");
}
}
int main(){
    try{FpScope environment(0);profileAndBinder();preparedPanEndpoints();
        for(const auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){FpScope inherited(mode);bandAdapterGoldens();readerAndGateAdapters();controllerAffineRoutes();controllerAffineRecordTransitions();controllerTapTempoWowGain();controllerHeadTimeScalarNumeric();controllerHeadTimeOwnerRoutes();controllerHeadTimeFootprints();controllerHeadTimeNativeRoutes();controllerSyncTimeNumeric();controllerSyncTimeOwnerRoutes();controllerSyncTimeCallerBranches();controllerSyncTimeNativeRoutes();}
        actualCoreSlots();legacyVoidAndChecked();ownerStatusAndNativeSection();runtimeLatchRecovery();adapterRecovery(Profile::experimentalMacPrimitives);adapterRecovery(Profile::windowsPe);
        std::printf("%u synthetic integration checks; no reference PCM/Source\n",checks);return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
