#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include <array>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <type_traits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This OWN lifecycle/state replay requires Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
using State=mac::MacAmpRoutingState;
static_assert(std::is_standard_layout_v<State> && std::is_trivially_copyable_v<State>);
static_assert(sizeof(float)==4 && std::numeric_limits<float>::is_iec559);
using Image=std::array<unsigned char,sizeof(State)>;
using Mask=std::array<bool,sizeof(State)>;
std::atomic<bool> trackHeap{false};
std::atomic<unsigned long long> newCalls{0},deleteCalls{0};
unsigned long long checks=0,failures=0,maskCases=0,comparedStateBytes=0;
unsigned long long acceptedSnaps=0,rejectedSnaps=0,effectPairs=0,ownBlocks=0;
unsigned goldenSnapshots=0,goldenBytes=0;

void expect(bool ok,const char* label) {
    ++checks;if(!ok){++failures;if(failures<=16)std::fprintf(stderr,"FAIL %s at check%llu\n",label,checks);}
}
std::uint64_t fpcr() noexcept {std::uint64_t v;asm volatile("mrs %0,fpcr":"=r"(v)::"memory");return v;}
void ownFpcr(std::uint64_t v) noexcept {asm volatile("msr fpcr,%0\n\tisb"::"r"(v):"memory");}
std::uint32_t bits(const float& f) noexcept {std::uint32_t v;std::memcpy(&v,&f,4);return v;}
float fromBits(std::uint32_t v) noexcept {float f;std::memcpy(&f,&v,4);return f;}
void put(float& f,std::uint32_t v) noexcept {std::memcpy(&f,&v,4);}
Image image(const State& s) noexcept {Image b;std::memcpy(b.data(),&s,b.size());return b;}
std::size_t offset(const State& s,const void* p) noexcept {
    return static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(p)-reinterpret_cast<std::uintptr_t>(&s));
}
template<class T> void writeExpected(Image& b,const State& s,const T& field,const T& value) noexcept {
    std::memcpy(b.data()+offset(s,&field),&value,sizeof(T));
}
void writeFloatExpected(Image& b,const State& s,const float& field,std::uint32_t v) noexcept {
    std::memcpy(b.data()+offset(s,&field),&v,4);
}
template<class T> void allow(Mask& m,const State& s,const T& field) noexcept {
    const auto start=offset(s,&field);for(std::size_t i=0;i<sizeof(T);++i)m[start+i]=true;
}
struct Guarded {
    std::array<unsigned char,64> before{};
    State s{};
    std::array<unsigned char,64> after{};
    explicit Guarded(unsigned char poison=0xa5) {
        for(unsigned i=0;i<64;++i){before[i]=static_cast<unsigned char>(i^0x81u);after[i]=static_cast<unsigned char>(i^0x6au);}
        // All object-representation bytes initialized, including padding.
        std::memset(&s,poison,sizeof(s));
    }
    void canaries()const {
        bool ok=true;for(unsigned i=0;i<64;++i)ok=ok&&before[i]==static_cast<unsigned char>(i^0x81u)&&after[i]==static_cast<unsigned char>(i^0x6au);
        expect(ok,"effect state canaries");
    }
};

Mask seedMask(const State& s) noexcept {
    Mask m{};
    for(unsigned i=0;i<3;++i){
        allow(m,s,s.fadeTiming[i].sampleRate);allow(m,s,s.fadeTiming[i].smoothingMilliseconds);
        allow(m,s,s.modelFade[i].current);allow(m,s,s.modelFade[i].target);allow(m,s,s.modelFade[i].remainingSamples);
        allow(m,s,s.alignment[i].delaySamples);allow(m,s,s.alignment[i].writeIndex);
    }
    allow(m,s,s.currentModel);allow(m,s,s.requestedModel);allow(m,s,s.pending);return m;
}
Mask snapMask(const State& s) noexcept {
    Mask m{};
    for(unsigned i=0;i<3;++i){
        allow(m,s,s.fadeTiming[i].sampleRate);allow(m,s,s.modelFade[i].current);
        allow(m,s,s.modelFade[i].target);allow(m,s,s.modelFade[i].remainingSamples);
        allow(m,s,s.alignment[i].samples);
    }
    allow(m,s,s.currentModel);return m;
}
std::size_t maskSize(const Mask& m) noexcept {std::size_t n=0;for(bool v:m)n+=v;return n;}
void compareMasked(const State& s,const Image& before,const Image& expected,const Mask& allowed) {
    const auto actual=image(s);bool same=true,preserved=true;
    for(std::size_t i=0;i<actual.size();++i){
        if(actual[i]!=expected[i]){same=false;if(failures<8)std::fprintf(stderr,"byte mismatch offset%zu actual%02x expected%02x\n",i,actual[i],expected[i]);}
        if(!allowed[i]&&actual[i]!=before[i])preserved=false;
    }
    expect(same,"all object bytes equal explicit field-effect expectation");
    expect(preserved,"all bytes outside potential write mask preserved incl padding");
    comparedStateBytes+=actual.size();++maskCases;
}

// Independent integer verdicts, not a second floating implementation:
// desired0 uses monotonic abs-bits<=epsilon. Near1, Sterbenz subtraction is
// exact: retained raw interval [1-167*2^-24,1+83*2^-23]. Its neighbors exceed
// epsilon. Outside[.5,2], no finite target can be close to1 by this epsilon.
std::uint32_t selectedBits(std::uint32_t old,bool one) noexcept {
    const bool retained=one?(old>=0x3f7fff59u&&old<=0x3f800053u)
                           :((old&0x7fffffffu)<=0x3727c5acu);
    return retained?old:(one?0x3f800000u:0u);
}
void initializeUnreadPoison(State& s,unsigned variant) noexcept {
    constexpr std::uint32_t poison[]={0x7f800001u,0xff800001u,0x7fc01234u,0xffc05678u,0x7f800000u,0xff800000u};
    for(unsigned m=0;m<3;++m){
        put(s.fadeTiming[m].sampleRate,poison[(variant+m)%6]);
        put(s.fadeTiming[m].smoothingMilliseconds,poison[(variant+m+1)%6]);
        put(s.modelFade[m].current,poison[(variant+m+2)%6]);
        put(s.modelFade[m].remainingSamples,poison[(variant+m+3)%6]);
        s.alignment[m].writeIndex=0xffffffffu-m;
        s.alignment[m].delaySamples=0xfeed0000u+m;
        for(unsigned i=0;i<128;++i)put(s.alignment[m].samples[i],poison[(variant+m+i)%6]);
    }
    s.pending=0xffu;s.currentModel=0xffffffffu;
}
void seedFields() {
    for(unsigned fill: {0u,0x5au,0xa5u,0xffu}) {
        Guarded f(static_cast<unsigned char>(fill));const auto before=image(f.s);auto expected=before;
        for(unsigned m=0;m<3;++m){
            writeFloatExpected(expected,f.s,f.s.fadeTiming[m].sampleRate,0x473b8000u);
            writeFloatExpected(expected,f.s,f.s.fadeTiming[m].smoothingMilliseconds,0x42480000u);
            writeFloatExpected(expected,f.s,f.s.modelFade[m].current,0);
            writeFloatExpected(expected,f.s,f.s.modelFade[m].target,0);
            writeFloatExpected(expected,f.s,f.s.modelFade[m].remainingSamples,0);
            writeExpected(expected,f.s,f.s.alignment[m].writeIndex,std::uint32_t{0});
            writeExpected(expected,f.s,f.s.alignment[m].delaySamples,std::uint32_t{0});
        }
        writeExpected(expected,f.s,f.s.currentModel,std::uint32_t{0});
        writeExpected(expected,f.s,f.s.requestedModel,std::uint32_t{0});
        writeExpected(expected,f.s,f.s.pending,std::uint8_t{0});
        const auto allowed=seedMask(f.s);expect(maskSize(allowed)==93,"seed69 fields plus24delay/index bytes only");
        const auto control=fpcr();mac::seedMacAmpRoutingOperationalFields(f.s);
        expect(fpcr()==control,"seed preserves FPCR");compareMasked(f.s,before,expected,allowed);f.canaries();
    }
}
void acceptedCase(unsigned requested,const std::array<std::uint32_t,3>& target,
                  std::uint32_t rate,unsigned variant) {
    Guarded f(static_cast<unsigned char>(variant*37u+0x15u));initializeUnreadPoison(f.s,variant);
    f.s.requestedModel=requested;
    for(unsigned m=0;m<3;++m)put(f.s.modelFade[m].target,target[m]);
    const auto before=image(f.s);auto expected=before;const auto allowed=snapMask(f.s);
    expect(maskSize(allowed)==1588,"snap52potential scalar bytes plus1536histories only");
    writeExpected(expected,f.s,f.s.currentModel,std::uint32_t{requested});
    for(unsigned m=0;m<3;++m){
        const auto chosen=selectedBits(target[m],m==requested);
        writeFloatExpected(expected,f.s,f.s.fadeTiming[m].sampleRate,rate);
        writeFloatExpected(expected,f.s,f.s.modelFade[m].target,chosen);
        writeFloatExpected(expected,f.s,f.s.modelFade[m].current,chosen);
        writeFloatExpected(expected,f.s,f.s.modelFade[m].remainingSamples,0u);
        std::memset(expected.data()+offset(f.s,&f.s.alignment[m].samples),0,512);
    }
    const auto control=fpcr();expect(mac::snapMacAmpRoutingForPrepare(f.s,fromBits(rate)),"finite numeric snap accepted despite unread poison");++acceptedSnaps;
    expect(fpcr()==control,"snap preserves FPCR");compareMasked(f.s,before,expected,allowed);f.canaries();
    // Repeating the effect must preserve exactly this same numerical image,
    // even though the resulting arbitrary pending/ms/index is not process-ready.
    expect(mac::snapMacAmpRoutingForPrepare(f.s,fromBits(rate)),"repeated narrow snap accepted");++acceptedSnaps;
    expect(image(f.s)==expected,"same narrow snap idempotent final state incl target bits");
}
void edgesAndPoison() {
    constexpr std::uint32_t targets[]={
        0x00000000u,0x80000000u,0x00000001u,0x80000001u,0x007fffffu,0x807fffffu,
        0x3727c5abu,0xb727c5abu,0x3727c5acu,0xb727c5acu,0x3727c5adu,0xb727c5adu,
        0x3f800000u,0x3f800001u,0x3f7fffffu,0x3f800053u,0x3f800054u,
        0x3f7fff59u,0x3f7fff58u,0x3f000000u,0x40000000u,0x7f7fffffu,0xff7fffffu};
    unsigned variant=0;
    for(unsigned requested=0;requested<3;++requested)for(unsigned slot=0;slot<3;++slot)for(auto edge:targets){
        std::array<std::uint32_t,3> old{{0xb727c5acu,0x3f800001u,0x40000000u}};
        old[slot]=edge;acceptedCase(requested,old,0x473b8000u,variant++);
    }
    constexpr std::uint32_t rates[]={0x00000001u,0x007fffffu,0x00800000u,0x3f800000u,0x473b8000u,0x7f7fffffu};
    for(auto rate:rates)for(unsigned requested=0;requested<3;++requested)
        acceptedCase(requested,{{0x80000000u,0x3f800053u,0x3727c5acu}},rate,variant++);
    std::uint32_t random=0x8aa53b1du;
    for(unsigned test=0;test<256;++test){
        std::array<std::uint32_t,3> old{};
        for(auto& v:old){random=random*1664525u+1013904223u;v=random;if((v&0x7f800000u)==0x7f800000u)v^=0x00800000u;}
        acceptedCase(test%3,old,0x473b8000u,variant++);
    }
}
void rejectedCase(std::uint32_t rate,unsigned requested,int badTarget,
                  std::uint32_t targetBits) {
    Guarded f;initializeUnreadPoison(f.s,2);f.s.requestedModel=requested;
    for(unsigned m=0;m<3;++m)put(f.s.modelFade[m].target,m==1?0x3f800000u:0u);
    if(badTarget>=0)put(f.s.modelFade[static_cast<unsigned>(badTarget)].target,targetBits);
    const auto before=image(f.s);const auto control=fpcr();
    expect(!mac::snapMacAmpRoutingForPrepare(f.s,fromBits(rate)),"only declared invalid input rejected");++rejectedSnaps;
    expect(image(f.s)==before,"invalid snapshot rejected before any state byte store");
    expect(fpcr()==control,"rejection preserves FPCR");f.canaries();
}
void invalidInputs() {
    constexpr std::uint32_t bad[]={0x00000000u,0x80000000u,0xbf800000u,0x7f800000u,0xff800000u,0x7fc00000u,0x7f800001u,0xff800001u};
    for(auto v:bad)rejectedCase(v,1,-1,0);
    rejectedCase(0x473b8000u,3,-1,0);rejectedCase(0x473b8000u,0xffffffffu,-1,0);
    constexpr std::uint32_t nonfinite[]={0x7f800000u,0xff800000u,0x7fc00001u,0xffc12345u,0x7f800001u,0xff800001u};
    for(unsigned m=0;m<3;++m)for(auto v:nonfinite)rejectedCase(0x473b8000u,1,static_cast<int>(m),v);
}

struct ObservedSnapshot {unsigned completedFrames;std::array<std::uint32_t,17> words;std::uint8_t pending;};
#include "MacAmpRoutingObservedGolden.inc"
std::array<std::uint32_t,17> capture69(const State& s) noexcept {
    std::array<std::uint32_t,17> v{};
    for(unsigned m=0;m<3;++m){v[m*5]=bits(s.fadeTiming[m].sampleRate);v[m*5+1]=bits(s.fadeTiming[m].smoothingMilliseconds);
        v[m*5+2]=bits(s.modelFade[m].current);v[m*5+3]=bits(s.modelFade[m].target);v[m*5+4]=bits(s.modelFade[m].remainingSamples);}
    v[15]=s.requestedModel;v[16]=s.currentModel;return v;
}
void compareGolden(const State& s,const ObservedSnapshot& e) {
    expect(capture69(s)==e.words&&s.pending==e.pending,"fixed retained69B equals declared OWN order witness");
    ++goldenSnapshots;goldenBytes+=69;
}
void identity(float*,void* p) noexcept {++*static_cast<unsigned*>(p);}
void orders() {
    // Both histories start OWN-zero by storage policy, never source cold evidence.
    State a{};mac::seedMacAmpRoutingOperationalFields(a);
    expect(mac::snapMacAmpRoutingForPrepare(a,48000.f),"orderA snap existingrequested0");
    expect(mac::requestMacAmpModel(1.f,a),"orderA explicit request1 after barrier");
    compareGolden(a,observedRoutingSnapshots[0]);
    std::array<unsigned,3> calls{};
    const std::array<mac::MacAmpActiveBody32,3> bodies{{{identity,&calls[0]},{identity,&calls[1]},{identity,&calls[2]}}};
    struct Audio {std::uint32_t before=0x91827364u;std::array<float,32> ownZero{};std::uint32_t after=0xabcdef90u;} audio;
    for(unsigned block=1;block<=8;++block){
        audio.ownZero.fill(0.f);
        expect(mac::processMacAmpRoutingBlock32(audio.ownZero.data(),bodies,a),"orderA OWN identity block accepted");++ownBlocks;
        expect(audio.before==0x91827364u&&audio.after==0xabcdef90u,"own audio canaries");
        if(block==4)compareGolden(a,observedRoutingSnapshots[1]);
        if(block==8)compareGolden(a,observedRoutingSnapshots[2]);
    }
    expect(calls[0]==8&&calls[1]==0&&calls[2]==0,"own bodies follow explicit orderA state only");
    State b{};mac::seedMacAmpRoutingOperationalFields(b);
    expect(mac::requestMacAmpModel(1.f,b),"orderB explicit request1 before barrier");
    expect(b.currentModel==0&&b.requestedModel==1&&b.pending==1,"orderB retains explicit pending before barrier");
    expect(mac::snapMacAmpRoutingForPrepare(b,48000.f),"orderB snap existingrequested1");
    expect(b.currentModel==1&&b.requestedModel==1&&b.pending==1,"orderB snap copiesrequested yet preservespending");
    for(unsigned m=0;m<3;++m)
        expect(bits(b.modelFade[m].current)==(m==1?0x3f800000u:0u)
            &&bits(b.modelFade[m].target)==(m==1?0x3f800000u:0u)
            &&bits(b.modelFade[m].remainingSamples)==0,"orderB selected fades snapped without scheduling");
    expect(capture69(b)!=observedRoutingSnapshots[0].words,"distinct order witnesses produce distinct numeric states");
    expect(mac::requestMacAmpModel(1.f,b)&&b.pending==0,"later duplicate selector consumes existingpending by frozen selector");
}
void realtimeEffects() {
    Guarded f;const auto control=fpcr();
    for(unsigned i=0;i<4096;++i){
        mac::seedMacAmpRoutingOperationalFields(f.s);
        f.s.requestedModel=i%3;f.s.pending=0xffu;
        put(f.s.fadeTiming[1].smoothingMilliseconds,0x7f800001u);
        f.s.alignment[0].writeIndex=0xffffffffu;
        expect(mac::snapMacAmpRoutingForPrepare(f.s,48000.f),"RT pair accepts unread poison");++effectPairs;
    }
    expect(fpcr()==control,"RT effects preserve FPCR");f.canaries();
}
void run(unsigned mode) {
    ownFpcr(mode);expect(fpcr()==mode,"own FPCR0/FZ1 installed");
    trackHeap=true;seedFields();edgesAndPoison();invalidInputs();orders();realtimeEffects();trackHeap=false;
    expect(fpcr()==mode,"all effects preserve own FPCR scope");
}
} // namespace

void* operator new(std::size_t n) {
    if(trackHeap.load())++newCalls;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc{};
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {if(trackHeap.load())++deleteCalls;std::free(p);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept {::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t a) {
    if(trackHeap.load())++newCalls;void* p=nullptr;
    if(posix_memalign(&p,static_cast<std::size_t>(a),n?n:1)==0)return p;throw std::bad_alloc{};
}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t) noexcept {if(trackHeap.load())++deleteCalls;std::free(p);}
void operator delete[](void* p,std::align_val_t a) noexcept {::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a) noexcept {::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a) noexcept {::operator delete(p,a);}

int main() {
    const auto incoming=fpcr();run(0);run(0x01000000u);ownFpcr(incoming);
    expect(fpcr()==incoming,"incoming FPCR restored by OWN test");
    expect(newCalls.load()==0&&deleteCalls.load()==0,"zero new/delete incl aligned operators");
    expect(std::strlen(observedRoutingPayloadSha)==64,"retained typed-data SHA label present");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"mask_cases\":%llu,\"compared_state_bytes\":%llu,\"accepted_snaps\":%llu,\"rejected_snaps\":%llu,\"rt_effect_pairs\":%llu,\"own_identity_blocks\":%llu,\"retained69_snapshots\":%u,\"retained_compared_bytes\":%u,\"new_calls\":%llu,\"delete_calls\":%llu,\"scope\":\"OWN/source-static field effects; retained69B only for explicit OWN order witness; no source coldhistory/hostrestore/preparecount/audio claim\"}\n",
        failures?"false":"true",checks,failures,maskCases,comparedStateBytes,acceptedSnaps,rejectedSnaps,effectPairs,ownBlocks,goldenSnapshots,goldenBytes,newCalls.load(),deleteCalls.load());
    return failures?1:0;
}
