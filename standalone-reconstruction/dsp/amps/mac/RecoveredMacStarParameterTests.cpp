#include "RecoveredMacStarParameter.hpp"
#include "RecoveredMacStarCurrentMaster.hpp"
#include "MacStarParameterOwnedA64.hpp"
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error These OWNED A64 instruction comparisons require Apple ARM64.
#endif

namespace {
namespace mac=reloaded::dsp::amps::mac;
using Node=mac::StarParameter64;
#include "MacStarParameterGolden.inc"
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,nodeComparisons=0,masterComparisons=0;
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float fromBits(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr, %0"::"r"(value):"memory");}
struct RestoreFp{std::uint64_t value=fpcr();~RestoreFp(){setFpcr(value);}};
void expect(bool ok,const char* message){
    ++checks;if(!ok){++failures;if(failures<16)std::fprintf(stderr,"FAIL %s\n",message);}
}
template<class T> struct Guarded {
    std::array<std::uint8_t,64> prefix;
    T value{};
    std::array<std::uint8_t,64> suffix;
    Guarded(){prefix.fill(0xc7);suffix.fill(0x5d);}
    bool intact()const{
        for(auto byte:prefix)if(byte!=0xc7)return false;
        for(auto byte:suffix)if(byte!=0x5d)return false;
        return true;
    }
};
Node patternedNode(){
    Node node;
    // Every byte has a defined own origin; no external object/pointer loaded.
    for(unsigned i=0;i<node.reserved14.size();++i)node.reserved14[i]=std::byte(0xd0+i);
    for(unsigned i=0;i<node.ownerBytes.size();++i)node.ownerBytes[i]=std::byte(0x71+i*7);
    for(unsigned i=0;i<node.reserved2d.size();++i)node.reserved2d[i]=std::byte(0xe1+i);
    node.declaredDefault=.5f;node.minimum=-2.f;node.maximum=3.f;node.skew=.37f;
    node.current=.25f;node.target=.75f;node.increment=.125f;
    return node;
}
bool same(const Node& a,const Node& b){return std::memcmp(&a,&b,sizeof(Node))==0;}
bool preservedOutside(const Node& before,const Node& after,const bool* writable){
    const auto* a=reinterpret_cast<const std::uint8_t*>(&before);
    const auto* b=reinterpret_cast<const std::uint8_t*>(&after);
    for(unsigned i=0;i<64;++i)if(!writable[i]&&a[i]!=b[i])return false;
    return true;
}
void compareSet(Guarded<Node>& actual,float target){
    Guarded<Node> reference;reference.value=actual.value;const Node before=actual.value;
    ownedStarReference::target(&reference.value,target);
    const bool accepted=mac::setStarParameter64Target(actual.value,target);
    ++nodeComparisons;
    expect(accepted&&same(actual.value,reference.value),"setter matches OWNED A64 all64B");
    bool writable[64]{};
    for(unsigned i=0x28;i<0x2c;++i)writable[i]=true;
    writable[0x2c]=true;
    for(unsigned i=0x34;i<0x3c;++i)writable[i]=true;
    expect(preservedOutside(before,actual.value,writable),"setter preserves owner,metadata,padding,steps,current");
    expect(actual.intact()&&reference.intact(),"setter canaries");
}
void compareTick(Guarded<Node>& actual,bool callback=true,bool force=false,std::uint32_t flags=1){
    Guarded<Node> reference;reference.value=actual.value;const Node before=actual.value;
    Guarded<float> actualOut,referenceOut;
    actualOut.value=referenceOut.value=fromBits(0x7fc14321);
    const bool refEmit=ownedStarReference::tick(&reference.value,referenceOut.value,callback,force?flags:0);
    const bool emitted=force?mac::forceStarParameter64(actual.value,actualOut.value,callback)
                            :mac::advanceStarParameter64(actual.value,actualOut.value,callback);
    ++nodeComparisons;
    const bool ok=emitted==refEmit&&same(actual.value,reference.value)&&bits(actualOut.value)==bits(referenceOut.value);
    expect(ok,force?"force matches OWNED A64 all64B+emission":"advance matches OWNED A64 all64B+emission");
    if(!ok&&failures<16)std::fprintf(stderr,"mode=%u steps=%u remaining=%u dirty=%u current=%08x/%08x increment=%08x\n",actual.value.mode,actual.value.steps,actual.value.remaining,actual.value.dirty,bits(actual.value.current),bits(reference.value.current),bits(actual.value.increment));
    bool writable[64]{};writable[0x2c]=true;
    for(unsigned i=0x34;i<0x38;++i)writable[i]=true;
    for(unsigned i=0x3c;i<0x40;++i)writable[i]=true;
    expect(preservedOutside(before,actual.value,writable),"tick preserves increment,steps,owner,metadata,padding");
    expect(actual.intact()&&reference.intact()&&actualOut.intact()&&referenceOut.intact(),"tick state/output canaries");
}
void compareMaster(float current,const std::array<float,22>& points,std::uint64_t expectedFpcr){
    Guarded<mac::StarMasterCurrent> actual;
    actual.value={-17.f,-19.f};
    const float reference=ownedStarReference::master(current,points.data());
    const bool accepted=mac::starMasterFromFiniteCurrent(current,actual.value);
    ++masterComparisons;
    const bool ok=accepted&&bits(actual.value.nativeCurrent)==bits(current)
        &&bits(actual.value.compensationDecibels)==bits(reference);
    expect(ok,"current Master preserves raw float and matches OWNED A64 curve");
    if(!ok&&failures<16)std::fprintf(stderr,"master=%08x raw=%08x db=%08x/%08x FPCR=%llx\n",bits(current),bits(actual.value.nativeCurrent),bits(actual.value.compensationDecibels),bits(reference),static_cast<unsigned long long>(fpcr()));
    expect(actual.intact()&&fpcr()==expectedFpcr,"Master redzones and caller FPCR preserved");
}

void deterministicNodes(){
    for(std::uint32_t mode:{0u,1u,2u,7u})for(std::uint32_t steps:{0u,1u,96u,256u,0xffffffffu})
    for(std::uint8_t dirty:{std::uint8_t(0),std::uint8_t(1),std::uint8_t(0x80)})
    for(std::uint32_t remaining:{0u,3u}){
        Guarded<Node> actual;actual.value=patternedNode();
        actual.value.mode=mode;actual.value.steps=steps;actual.value.dirty=dirty;actual.value.remaining=remaining;
        compareTick(actual,false);compareTick(actual,false,true);
        // Exercise steps0 with an old remaining>0 BEFORE a setter can change it.
        compareTick(actual);
        compareSet(actual,.75f);compareSet(actual,.3f);
        for(unsigned i=0;i<5;++i)compareTick(actual);
        compareTick(actual,true,true,3); // Source force tests bit0; value3 also force.
        compareTick(actual);
    }
    Guarded<Node> stale;stale.value=patternedNode();stale.value.steps=0;stale.value.remaining=3;
    compareSet(stale,.5f);
    expect(stale.value.remaining==3,"steps0 setter preserves stale remaining");
    const float increment=stale.value.increment;
    compareTick(stale);
    expect(stale.value.remaining==2&&bits(stale.value.current)==bits(.25f+increment),"steps0+remaining still takes FADD path");
    stale.value.current=.5f;stale.value.target=.5f;stale.value.increment=0.f;stale.value.remaining=0;
    compareSet(stale,.3f);expect(bits(stale.value.increment)==0xbe4cccccu,"cold inner master stale increment vector");
    compareTick(stale,true,true);
    expect(bits(stale.value.current)==0x3e99999au&&bits(stale.value.increment)==0xbe4cccccu,"force preserves cold stale increment");
    // Numeric metadata and opaque bytes are not consulted by the raw primitive.
    stale.value.minimum=fromBits(0x7fc00421);stale.value.maximum=std::numeric_limits<float>::infinity();
    stale.value.skew=-std::numeric_limits<float>::infinity();
    compareSet(stale,1.25f);compareTick(stale,true,true);
    expect(bits(stale.value.current)==bits(1.25f),"raw node does not clamp to metadata or unit range");
    for(std::uint32_t zero:{0u,0x80000000u}){
        stale.value=patternedNode();stale.value.current=fromBits(zero);stale.value.target=fromBits(zero);
        stale.value.increment=fromBits(zero);stale.value.dirty=0;
        compareSet(stale,fromBits(zero^0x80000000u));
        expect(stale.value.dirty==0,"signed zeros compare equal for dirty");
        compareTick(stale,true,true);
    }
}

void rampSequences(const std::array<float,22>& points,std::uint64_t expectedFpcr){
    for(const auto& golden:handlerRampGolden){
        Guarded<Node> actual;actual.value=patternedNode();actual.value.steps=golden.steps;
        actual.value.current=actual.value.target=fromBits(golden.start);actual.value.remaining=0;
        actual.value.dirty=golden.start==golden.target?1:0;
        actual.value.increment=0.f;compareSet(actual,fromBits(golden.target));
        expect(bits(actual.value.increment)==golden.increment,"exact static increment vector");
        for(unsigned i=0;i<golden.steps;++i){compareTick(actual);compareMaster(actual.value.current,points,expectedFpcr);}
        expect(bits(actual.value.current)==golden.afterSteps,"exact static after96 vector");
        if(golden.start!=golden.target)expect(actual.value.remaining==0&&actual.value.dirty==1,"last FADD retains dirty at remaining0");
        compareTick(actual);
        expect(bits(actual.value.current)==golden.afterSnap&&actual.value.dirty==0,"extra exact-target snap vector");
        compareTick(actual);
    }
    Guarded<Node> normal;normal.value=patternedNode();normal.value.current=normal.value.target=0.f;
    normal.value.increment=0.f;normal.value.steps=96;normal.value.remaining=0;normal.value.dirty=0;
    compareSet(normal,1.f);float previous=0.f;
    for(unsigned i=0;i<32;++i){compareTick(normal);expect(normal.value.current>=previous&&normal.value.current>=0.f,"normal96 transition is nonnegative and monotonic");previous=normal.value.current;}
    compareSet(normal,1.f);
    expect(normal.value.remaining==96,"duplicate target while dirty restarts full96");
    for(unsigned i=0;i<96;++i)compareTick(normal);
    expect(normal.value.remaining==0&&normal.value.dirty==1,"restarted ramp retains dirty before final snap");
    compareTick(normal);expect(normal.value.current==1.f&&normal.value.dirty==0,"restarted sequence snaps exactly");
}

void guards(){
    const float invalids[]{fromBits(0x7fc12345),fromBits(0x7f800001),
        std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity()};
    for(float invalid:invalids){
        Guarded<Node> actual;actual.value=patternedNode();const Node before=actual.value;
        expect(!mac::setStarParameter64Target(actual.value,invalid)&&same(actual.value,before),"invalid target rejects before any byte mutation");
        Guarded<mac::StarMasterCurrent> output;output.value={fromBits(0x7fc00421),-29.f};const auto old=output.value;
        expect(!mac::starMasterFromFiniteCurrent(invalid,output.value)&&std::memcmp(&old,&output.value,sizeof(old))==0,"invalid current Master output unchanged");
        expect(actual.intact()&&output.intact(),"invalid target/Master canaries");
        constexpr float Node::*fields[]{&Node::target,&Node::current,&Node::increment};
        for(auto field:fields){
            actual.value=patternedNode();actual.value.*field=invalid;actual.value.remaining=3;
            const Node bad=actual.value;float emitted=fromBits(0x7fc08821);
            expect(!mac::setStarParameter64Target(actual.value,.5f)&&same(actual.value,bad),"nonfinite operational field setter guard");
            expect(!mac::advanceStarParameter64(actual.value,emitted)&&same(actual.value,bad)&&bits(emitted)==0x7fc08821,"nonfinite node tick atomic rejection");
            expect(!mac::forceStarParameter64(actual.value,emitted)&&same(actual.value,bad)&&bits(emitted)==0x7fc08821,"nonfinite node force atomic rejection");
            expect(!mac::forceStarParameter64(actual.value,emitted,false)&&same(actual.value,bad),"callback absent preserves even invalid fields");
            actual.value.dirty=0;const Node clean=actual.value;
            expect(!mac::advanceStarParameter64(actual.value,emitted)&&same(actual.value,clean),"clean node no-op precedes operational guard");
        }
    }
    Guarded<Node> extreme;extreme.value=patternedNode();
    extreme.value.current=-std::numeric_limits<float>::max();extreme.value.steps=1;
    const Node before=extreme.value;
    expect(!mac::setStarParameter64Target(extreme.value,std::numeric_limits<float>::max())&&same(before,extreme.value),"own overflow guard rejects setter before mutation");
    extreme.value=patternedNode();extreme.value.current=extreme.value.increment=std::numeric_limits<float>::max();
    extreme.value.remaining=2;const Node overflow=extreme.value;float emitted=-77.f;
    expect(!mac::advanceStarParameter64(extreme.value,emitted)&&same(extreme.value,overflow)&&emitted==-77.f,"own overflow tick guard leaves counter/state/output intact");
    expect(mac::forceStarParameter64(extreme.value,emitted)&&emitted==.75f&&extreme.value.increment==std::numeric_limits<float>::max(),"force preserves finite extreme stale increment");
    expect(extreme.intact(),"overflow guard canaries");
}

void randomComparisons(const std::array<float,22>& points,std::uint64_t expectedFpcr){
    std::uint32_t random=0x5a7139cdu;
    auto next=[&](){return random=1664525u*random+1013904223u;};
    constexpr std::uint32_t counts[]{0,1,96,256,0xffffffffu};
    for(unsigned i=0;i<4096&&failures==0;++i){
        Guarded<Node> actual;actual.value=patternedNode();
        auto bounded=[&](){const auto word=next();return fromBits((word%0x40000000u)|(word&0x80000000u));};
        actual.value.current=bounded();actual.value.target=bounded();actual.value.increment=bounded();
        actual.value.mode=next()%4;actual.value.steps=counts[next()%5];
        actual.value.remaining=next()%5;actual.value.dirty=std::uint8_t(next());
        const float target=bounded();compareSet(actual,target);
        for(unsigned tick=0;tick<4;++tick)compareTick(actual,(next()&3)!=0);
        compareTick(actual,true,true);
    }
    for(unsigned i=0;i<65536&&failures==0;++i){
        const auto word=next();
        const float current=fromBits(((word&0x7fffffffu)%0x7f800000u)|(word&0x80000000u));
        compareMaster(current,points,expectedFpcr);
    }
}
} // namespace

void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main(){
    RestoreFp restore;std::array<float,22> points;std::memcpy(points.data(),handlerMasterPointWords,sizeof(points));
    news=0;deletes=0;countHeap=true;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}){
        setFpcr(mode);expect(fpcr()==mode,"set caller FPCR0/FZ1");
        deterministicNodes();rampSequences(points,mode);guards();
        for(const auto& vector:handlerMasterGolden){
            mac::StarMasterCurrent actual{-9,-11};
            expect(mac::starMasterFromFiniteCurrent(fromBits(vector.input),actual)
                &&bits(actual.nativeCurrent)==vector.input&&bits(actual.compensationDecibels)==vector.decibels,"static exact Master current/db vector");
            compareMaster(fromBits(vector.input),points,mode);
        }
        mac::StarMasterCurrent below{},above{},extreme{};
        expect(mac::starMasterFromFiniteCurrent(-.5f,below)&&below.nativeCurrent==-.5f&&below.compensationDecibels<fromBits(0xc2895c29),"negative current extrapolates first segment without clamp");
        expect(mac::starMasterFromFiniteCurrent(fromBits(0x3f800004),above)&&bits(above.nativeCurrent)==0x3f800004&&bits(above.compensationDecibels)==0,"positive overshoot raw current retained with final y0");
        expect(mac::starMasterFromFiniteCurrent(-std::numeric_limits<float>::max(),extreme)&&bits(extreme.compensationDecibels)==0xff800000,"finite extreme source curve overflow preserved as minusInf dB");
        randomComparisons(points,mode);expect(fpcr()==mode,"node and Master leave caller FPCR unchanged");
    }
    countHeap=false;expect(news==0&&deletes==0,"zero new/delete after owned setup");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"node_byte_comparisons\":%llu,\"master_numeric_comparisons\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"source_static_and_owned_a64_transcription\",\"original_executed\":false}\n",failures?"false":"true",checks,nodeComparisons,masterComparisons,failures,news.load(),deletes.load());
    return failures?1:0;
}
