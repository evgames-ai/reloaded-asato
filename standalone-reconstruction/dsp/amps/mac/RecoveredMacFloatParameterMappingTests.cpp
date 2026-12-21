#include "RecoveredMacFloatParameterMapping.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <dlfcn.h>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error The OWN A64 comparison requires Apple ARM64 and normal system math.
#endif

namespace mac=reloaded::dsp::amps::mac;
using D=mac::MacFloatParameterDescriptor;
using U=mac::MacFloatParameterUpdate;
extern "C" float ownedMacFloatInverse(const D*,float) noexcept;
extern "C" float ownedMacFloatForward(const D*,float) noexcept;
extern "C" unsigned ownedMacFloatGate(const D*,float,float,float*) noexcept;

namespace {
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,baseCases=0,comparedFloats=0,comparedStatuses=0;
unsigned long long unchanged=0,assigned=0,derivedCalls=0,analyticChecks=0;
unsigned activeOp=0,activeDescriptor=0;
std::uint32_t activeInput=0,activeIncoming=0;
std::uint64_t activeMode=0;
CC_SHA256_CTX actualHash{},ownedHash{},derivedHash{};
constexpr char expectedInputSha[]="419cc2a08c56e53d36b898dc45daf64ca2341b2fa91691fe1d471fe0a669ba46";
constexpr std::uint32_t descriptorWords[][4]{
 {0x00000000,0x3f800000,0x00000000,0x3f800000},
 {0xbf800000,0x3f800000,0x3e800000,0x3f800000},
 {0xc0000000,0x40c00000,0xbe800000,0x3f800000},
 {0xc2700000,0x41400000,0x3dcccccd,0x407350b1},
 {0xc2c00000,0x41400000,0x3dcccccd,0x3f800000},
 {0xc1400000,0x41400000,0x3c23d70a,0x3f800000},
 {0x00000000,0x42c80000,0x3c23d70a,0x3f000000},
 {0xc2200000,0x42700000,0x3a83126f,0x40000000},
 {0x00000000,0x3f800000,0x00000001,0x3f800000},
 {0x00000000,0x3f800000,0x00000000,0x00000001},
 {0xe0ad78ec,0x60ad78ec,0x501502f9,0x3e000000},
 {0x00000000,0x3f800000,0x80000000,0x3f800000},
 {0x80000000,0x3f800000,0x3e000000,0x3f800000},
 {0xbf800000,0x80000000,0xbf800000,0x3f800000},
 {0xfe7fffff,0x7e7fffff,0x00000000,0x3f800000},
 {0xbf800000,0x3f800000,0x7f7fffff,0x3f800000},
};
constexpr std::uint32_t normalFixed[]{0,0x80000000,1,0x007fffff,0x00800000,0x01000000,0x02000000,0x2f800000,
 0x3dcccccc,0x3dcccccd,0x3dccccce,0x3e7fffff,0x3e800000,0x3e800001,
 0x3effffff,0x3f000000,0x3f000001,0x3f3fffff,0x3f400000,0x3f400001,0x3f7ffffe,0x3f7fffff,0x3f800000};
constexpr std::uint32_t physicalFixed[]{0,0x80000000,1,0x80000001,0x007fffff,0x807fffff,0x00800000,0x80800000,
 0x3dcccccc,0x3dcccccd,0x3dccccce,0xbdcccccd,0x3e800000,0xbe800000,
 0x3f000000,0xbf000000,0x3f400000,0xbf400000,0x3f800000,0xbf800000,
 0x40000000,0xc0000000,0x41400000,0xc1400000,0x42700000,0xc2700000,
 0x42c00000,0xc2c00000,0x7f7fffff,0xff7fffff,0x60ad78ec,0xe0ad78ec,
 0x35c00000,0x35700000,0x3e000000,0xbe000000};
constexpr std::uint32_t extraGates[][3]{
 {0,0x80000000,0},{0,0,0x80000000},
 {1,0xbf400000,0x3e000000},{1,0xbf400000,0x3dcccccd},
 {4,0x35c00000,0x3f638e39},{4,0,0x3f638e39},
 {0,0x3f000000,0x3f000001},{1,0x3e800000,0x3f200000},
 {8,0x3f000000,0x3f000000}};
std::uint32_t bits(float value){std::uint32_t w;std::memcpy(&w,&value,4);return w;}
float fromBits(std::uint32_t w){float value;std::memcpy(&value,&w,4);return value;}
D descriptor(unsigned i){D d;std::memcpy(&d,descriptorWords[i],16);return d;}
std::uint64_t fpcr(){std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v));return v;}
void setFpcr(std::uint64_t v){asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t original=fpcr();~RestoreFp(){setFpcr(original);}};
void expect(bool okay,const char* message){
    ++checks;
    if(!okay){++failures;if(failures<9)std::fprintf(stderr,
        "FAIL %s mode=%08llx descriptor=%u op=%u input=%08x incoming=%08x\n",message,
        static_cast<unsigned long long>(activeMode),activeDescriptor,activeOp,activeInput,activeIncoming);}
}
void hex(const unsigned char* digest,char* output){
    constexpr char digits[]="0123456789abcdef";
    for(unsigned i=0;i<32;++i){output[2*i]=digits[digest[i]>>4];output[2*i+1]=digits[digest[i]&15];}output[64]=0;
}
void hashWords(CC_SHA256_CTX& ctx,const std::uint32_t* words,unsigned count){CC_SHA256_Update(&ctx,words,count*4);}
template<class T> struct Guarded {
    std::array<std::uint32_t,16> before;
    T value{};
    std::array<std::uint32_t,16> after;
    Guarded(){before.fill(0x63bd29a7);after.fill(0xe1725c49);}
    bool intact()const{for(auto x:before)if(x!=0x63bd29a7)return false;for(auto x:after)if(x!=0xe1725c49)return false;return true;}
};
template<class F> void forEachCase(F function){
    std::array<std::uint32_t,344> normal{};unsigned ni=0;
    for(auto w:normalFixed)normal[ni++]=w;
    for(unsigned i=0;i<=64;++i)normal[ni++]=bits(float(i)/64.f);
    std::uint32_t state=0x19c037a1;
    for(unsigned i=0;i<256;++i){state=state*1664525u+1013904223u;normal[ni++]=state%0x3f800001u;}
    std::array<std::uint32_t,292> physical{};unsigned pi=0;
    for(auto w:physicalFixed)physical[pi++]=w;
    state=0x72e19b43;
    for(unsigned i=0;i<256;++i){state=state*1664525u+1013904223u;physical[pi++]=state&0xff7fffffu;}
    expect(ni==normal.size()&&pi==physical.size(),"input-array extents");
    for(unsigned di=0;di<16;++di){
        for(unsigned op:{0u,1u})for(auto n:normal)function(di,op,n,0);
        for(auto x:physical)function(di,2,x,0);
        for(unsigned j=0;j<normal.size();++j)function(di,3,physical[(j*13+di*7)%physical.size()],normal[j]);
    }
    for(const auto& g:extraGates)function(g[0],3,g[1],g[2]);
}
void inputHash(char (&out)[65]){
    CC_SHA256_CTX ctx;CC_SHA256_Init(&ctx);unsigned count=0;
    forEachCase([&](unsigned di,unsigned op,std::uint32_t input,std::uint32_t incoming){
        hashWords(ctx,descriptorWords[di],4);const std::uint32_t rest[]{op,input,incoming};hashWords(ctx,rest,3);++count;
    });
    unsigned char digest[32];CC_SHA256_Final(digest,&ctx);hex(digest,out);
    expect(count==21193,"frozen case count");expect(std::strcmp(out,expectedInputSha)==0,"frozen independent Python raw input SHA256");
}
void runCase(unsigned di,unsigned op,std::uint32_t input,std::uint32_t incoming){
    activeDescriptor=di;activeOp=op;activeInput=input;activeIncoming=incoming;
    Guarded<D> candidateD,ownedD;candidateD.value=descriptor(di);ownedD.value=candidateD.value;const D saved=candidateD.value;
    Guarded<float> actual,owned;actual.value=fromBits(0x4f123456);owned.value=actual.value;
    volatile std::uint64_t frame[16];for(unsigned i=0;i<16;++i)frame[i]=0x7b3d1e9800000000ull+i;
    unsigned expectedStatus=1,actualStatus=0;
    if(op<2){
        owned.value=ownedMacFloatInverse(&ownedD.value,fromBits(input));
        const bool accepted=op==0?mac::macFloatProportionToPhysical(candidateD.value,fromBits(input),actual.value)
                                 :mac::macFloatFromNativeNormalized(candidateD.value,fromBits(input),actual.value);
        actualStatus=accepted?1:0;
    }else if(op==2){
        owned.value=ownedMacFloatForward(&ownedD.value,fromBits(input));
        actualStatus=mac::macFloatToNativeNormalized(candidateD.value,fromBits(input),actual.value)?1:0;
    }else{
        actual.value=fromBits(input);
        expectedStatus=ownedMacFloatGate(&ownedD.value,fromBits(input),fromBits(incoming),&owned.value);
        actualStatus=unsigned(mac::setMacFloatParameterNormalized(candidateD.value,fromBits(incoming),actual.value));
        if(expectedStatus==1){++unchanged;expect(bits(actual.value)==input,"duplicate retains original physical word");}else ++assigned;
    }
    ++baseCases;++comparedFloats;++comparedStatuses;
    const bool match=actualStatus==expectedStatus&&bits(actual.value)==bits(owned.value);
    expect(match,"C++ status/result equals independent OWN A64 bits");
    if(!match&&failures<9)std::fprintf(stderr,"actualStatus=%u expectedStatus=%u actual=%08x expected=%08x\n",actualStatus,expectedStatus,bits(actual.value),bits(owned.value));
    expect(std::isfinite(actual.value)&&std::isfinite(owned.value),"finite final result within OWN domain");
    expect(std::memcmp(&candidateD.value,&saved,16)==0&&std::memcmp(&ownedD.value,&saved,16)==0,"descriptors immutable");
    expect(candidateD.intact()&&ownedD.intact()&&actual.intact()&&owned.intact(),"descriptor/output red zones");
    bool frameOkay=true;for(unsigned i=0;i<16;++i)if(frame[i]!=0x7b3d1e9800000000ull+i)frameOkay=false;
    expect(frameOkay,"caller frame sentinels");expect(fpcr()==activeMode,"inherited FPCR preserved");
    const std::uint32_t prefix[]{std::uint32_t(activeMode),di,op,input,incoming};
    const std::uint32_t aw[]{actualStatus,bits(actual.value)},ow[]{expectedStatus,bits(owned.value)};
    hashWords(actualHash,prefix,5);hashWords(actualHash,aw,2);hashWords(ownedHash,prefix,5);hashWords(ownedHash,ow,2);
}
void analytic(){
    activeOp=10;activeDescriptor=0;activeInput=0;activeIncoming=0;
    auto exact=[&](bool result,float value,std::uint32_t expected,const char* message){expect(result&&bits(value)==expected,message);++analyticChecks;};
    float v=0.f;const D identity=descriptor(0),rational=descriptor(1),noSnap=descriptor(2);
    bool ok=mac::macFloatProportionToPhysical(rational,0.f,v);exact(ok,v,0xbf800000,"rational endpoint min");
    ok=mac::macFloatProportionToPhysical(rational,1.f,v);exact(ok,v,0x3f800000,"rational endpoint max");
    ok=mac::macFloatProportionToPhysical(rational,.0625f,v);exact(ok,v,0xbf400000,"positive half-step rounds away");
    ok=mac::macFloatProportionToPhysical(noSnap,.5f,v);exact(ok,v,0x40000000,"negative interval disables snap");
    ok=mac::macFloatProportionToPhysical(descriptor(15),1.f,v);exact(ok,v,0xbf800000,"interval larger than width is not replaced or forced to max");
    ok=mac::macFloatProportionToPhysical(descriptor(13),1.f,v);exact(ok,v,0x80000000,"FMINNM selects negative-zero max");
    float physical=fromBits(0x80000000);auto status=mac::setMacFloatParameterNormalized(identity,0.f,physical);
    expect(status==U::unchanged&&bits(physical)==0x80000000,"exact equality preserves old negative-zero word");
    physical=0.f;status=mac::setMacFloatParameterNormalized(identity,fromBits(0x80000000),physical);
    expect(status==U::unchanged&&bits(physical)==0,"FCMP regards opposite zero signs as equal");

    // Explicit OWN rational case: p=.1 -> physical=-.75 -> native n=.125.
    // Passing p to the native gate selects the inverse even though its result
    // quantizes to the same physical word. No public model/tag is assumed.
    float fromP=0.f,n=0.f,back=0.f;
    expect(mac::macFloatProportionToPhysical(rational,fromBits(0x3dcccccd),fromP)&&bits(fromP)==0xbf400000,"OWN p to physical");
    expect(mac::macFloatToNativeNormalized(rational,fromP,n)&&bits(n)==0x3e000000,"OWN physical to native n distinct from p");
    expect(mac::macFloatFromNativeNormalized(rational,n,back)&&bits(back)==bits(fromP),"OWN native n inverse");
    physical=fromP;status=mac::setMacFloatParameterNormalized(rational,n,physical);
    expect(status==U::unchanged&&bits(physical)==bits(fromP),"correct native n deduplicates");
    status=mac::setMacFloatParameterNormalized(rational,fromBits(0x3dcccccd),physical);
    expect(status==U::assigned&&bits(physical)==bits(fromP),"different normalized p selects assigned branch even with same physical bits");

    // OWN explicit [-96,12,.1,1] inputs. This is not a host seed/restore claim.
    const D factory=descriptor(4);physical=fromBits(0x35c00000);
    expect(mac::macFloatToNativeNormalized(factory,physical,n)&&bits(n)==0x3f638e39,"OWN factory epsilon normalization");
    status=mac::setMacFloatParameterNormalized(factory,fromBits(0x3f638e39),physical);
    expect(status==U::unchanged&&bits(physical)==0x35c00000,"OWN equal gate preserves local factory epsilon");
    expect(mac::macFloatFromNativeNormalized(factory,fromBits(0x3f638e39),back)&&bits(back)==0,"OWN inverse can differ from preserved current word");

    // By-value descriptor snapshots make all scalar/reference aliasing explicit.
    D alias=noSnap;const D before=alias;
    expect(mac::macFloatProportionToPhysical(alias,.25f,alias.interval)&&bits(alias.interval)==0,"output may alias caller descriptor interval");
    expect(bits(alias.minimum)==bits(before.minimum)&&bits(alias.maximum)==bits(before.maximum)&&bits(alias.skew)==bits(before.skew),"only aliased output descriptor field assigned");
    alias=rational;expect(mac::macFloatToNativeNormalized(alias,0.f,alias.skew)&&bits(alias.skew)==0x3f000000,"forward output may alias descriptor skew snapshot");
    alias=identity;status=mac::setMacFloatParameterNormalized(alias,.5f,alias.minimum);
    expect(status==U::assigned&&bits(alias.minimum)==0x3f000000&&bits(alias.maximum)==0x3f800000,"gate output may alias caller descriptor minimum");
    float scalar=.25f;expect(mac::macFloatToNativeNormalized(rational,scalar,scalar)&&bits(scalar)==0x3f200000,"scalar input/output alias uses entry value");
    expect(fpcr()==activeMode,"analytic calls preserve FPCR");
}
void rejection(){
    activeOp=11;const D good=descriptor(0);D bads[]{good,good,good,good,good,good,good,good};
    bads[0].maximum=0.f;bads[1].minimum=2.f;bads[2].interval=fromBits(0x7fc12345);
    bads[3].skew=0.f;bads[4].skew=-1.f;bads[5].minimum=fromBits(0xff800000);
    bads[6].minimum=fromBits(0xff7fffff);bads[6].maximum=fromBits(0x7f7fffff);
    bads[7].skew=fromBits(0x7f800000);
    for(auto d:bads){
        float out=fromBits(0x7fc54321);const auto saved=bits(out);
        expect(!mac::macFloatProportionToPhysical(d,.5f,out)&&bits(out)==saved,"OWN invalid descriptor inverse p no mutation");
        expect(!mac::macFloatFromNativeNormalized(d,.5f,out)&&bits(out)==saved,"OWN invalid descriptor inverse n no mutation");
        expect(!mac::macFloatToNativeNormalized(d,.5f,out)&&bits(out)==saved,"OWN invalid descriptor forward no mutation");
        expect(mac::setMacFloatParameterNormalized(d,.5f,out)==U::rejected&&bits(out)==saved,"OWN invalid descriptor gate no mutation");
    }
    for(auto w:{0x7fc12345u,0x7f800000u,0xff800000u,0xbdcccccdu,0x80000001u,0x3f800001u}){
        float out=fromBits(0x7fc54321);const auto saved=bits(out);const float n=fromBits(w);
        expect(!mac::macFloatProportionToPhysical(good,n,out)&&bits(out)==saved,"OWN out-of-domain p no mutation");
        expect(!mac::macFloatFromNativeNormalized(good,n,out)&&bits(out)==saved,"OWN out-of-domain n no mutation");
        float current=.5f;expect(mac::setMacFloatParameterNormalized(good,n,current)==U::rejected&&bits(current)==0x3f000000,"OWN invalid incoming n preserves finite current");
    }
    for(auto w:{0x7fc12345u,0x7f800000u,0xff800000u}){
        float out=fromBits(0x7fc54321);const auto saved=bits(out);
        expect(!mac::macFloatToNativeNormalized(good,fromBits(w),out)&&bits(out)==saved,"OWN nonfinite physical no mutation");
        float current=fromBits(w);expect(mac::setMacFloatParameterNormalized(good,.5f,current)==U::rejected&&bits(current)==w,"OWN nonfinite current preserves raw word");
    }
    D tiny{0.f,fromBits(1),0.f,1.f};float out=fromBits(0x4f123456);
    const bool accepted=mac::macFloatProportionToPhysical(tiny,0.f,out);
    expect(activeMode==0?accepted&&!bits(out):!accepted&&bits(out)==0x4f123456,"OWN ordered-width guard is inherited-FPCR domain, not source validity");
    expect(fpcr()==activeMode,"rejections preserve FPCR");
}
void derivedChains(){
    activeOp=12;
    for(unsigned di=0;di<16;++di)for(unsigned j=0;j<=64;++j){
        activeDescriptor=di;const D d=descriptor(di);const float p=float(j)/64.f;activeInput=bits(p);
        float a=0.f,n=0.f,b=0.f;
        const float oa=ownedMacFloatInverse(&d,p),on=ownedMacFloatForward(&d,oa),ob=ownedMacFloatInverse(&d,on);
        const bool accepted=mac::macFloatProportionToPhysical(d,p,a)&&mac::macFloatToNativeNormalized(d,a,n)&&mac::macFloatFromNativeNormalized(d,n,b);
        expect(accepted&&bits(a)==bits(oa)&&bits(n)==bits(on)&&bits(b)==bits(ob),"OWN p/physical/native n/inverse chain bits");
        float gated=a,ownGated=0.f;const auto ownStatus=ownedMacFloatGate(&d,oa,on,&ownGated);
        const auto status=mac::setMacFloatParameterNormalized(d,n,gated);
        expect(unsigned(status)==ownStatus&&bits(gated)==bits(ownGated)&&status==U::unchanged&&bits(gated)==bits(a),"derived native n dedupe preserves physical word");
        expect(fpcr()==activeMode,"derived chain inherits FPCR");
        const std::uint32_t row[]{std::uint32_t(activeMode),di,bits(p),bits(a),bits(n),bits(b),unsigned(status),bits(gated)};
        hashWords(derivedHash,row,8);derivedCalls+=4;
    }
}
void imports(){
    struct Import {const char* symbol;const void* address;} values[]{
        {"log",reinterpret_cast<const void*>(static_cast<double(*)(double)>(&::log))},
        {"exp",reinterpret_cast<const void*>(static_cast<double(*)(double)>(&::exp))},
        {"powf",reinterpret_cast<const void*>(&::powf)}};
    for(const auto& item:values){
        Dl_info info{};const bool found=dladdr(item.address,&info)!=0&&info.dli_fname;
        expect(found&&std::strstr(info.dli_fname,"/usr/lib/system/libsystem_m.dylib"),"ordinary Apple system math dependency");
        std::fprintf(stderr,"NORMAL_MATH %s image=%s symbol=%s\n",item.symbol,found?info.dli_fname:"unavailable",found&&info.dli_sname?info.dli_sname:"unavailable");
    }
}
} // namespace

void* operator new(std::size_t n){if(countHeap)++news;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {if(countHeap)++deletes;std::free(p);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept {::operator delete(p);}
void* operator new(std::size_t n,std::align_val_t alignment){
    if(countHeap)++news;void* p=nullptr;if(posix_memalign(&p,std::size_t(alignment),n?n:1)==0)return p;throw std::bad_alloc();
}
void* operator new[](std::size_t n,std::align_val_t a){return ::operator new(n,a);}
void operator delete(void* p,std::align_val_t) noexcept {if(countHeap)++deletes;std::free(p);}
void operator delete[](void* p,std::align_val_t a) noexcept {::operator delete(p,a);}
void operator delete(void* p,std::size_t,std::align_val_t a) noexcept {::operator delete(p,a);}
void operator delete[](void* p,std::size_t,std::align_val_t a) noexcept {::operator delete(p,a);}

int main(){
    static_assert(sizeof(D)==16&&std::is_trivially_copyable<D>::value);
    RestoreFp restore;setFpcr(0);char inputDigest[65];inputHash(inputDigest);imports();
    CC_SHA256_Init(&actualHash);CC_SHA256_Init(&ownedHash);CC_SHA256_Init(&derivedHash);
    countHeap=true;
    for(auto mode:{0ull,0x01000000ull}){
        setFpcr(mode);activeMode=mode;
        forEachCase([](unsigned di,unsigned op,std::uint32_t in,std::uint32_t n){runCase(di,op,in,n);});
        analytic();rejection();derivedChains();
    }
    countHeap=false;
    expect(news==0&&deletes==0,"zero C++ new/delete in operational calls (not a malloc claim)");
    unsigned char ad[32],od[32],dd[32];char actualDigest[65],ownedDigest[65],derivedDigest[65];
    CC_SHA256_Final(ad,&actualHash);CC_SHA256_Final(od,&ownedHash);CC_SHA256_Final(dd,&derivedHash);
    hex(ad,actualDigest);hex(od,ownedDigest);hex(dd,derivedDigest);
    expect(std::strcmp(actualDigest,ownedDigest)==0,"full ordered OWN output digest equality");
    expect(baseCases==42386&&comparedFloats==42386&&comparedStatuses==42386,"two-mode frozen comparison counts");
    setFpcr(restore.original);expect(fpcr()==restore.original,"entry FPCR restored by test harness");
    std::printf("{\"passed\":%s,\"scope\":\"OWN_A64_ONLY_NO_ORIGINAL\",\"checks\":%llu,\"failures\":%llu,\"baseCases\":%llu,\"comparedFloatWords\":%llu,\"comparedStatusWords\":%llu,\"unchangedGateCases\":%llu,\"assignedGateCases\":%llu,\"derivedCalls\":%llu,\"analyticChecks\":%llu,\"new\":%llu,\"delete\":%llu,\"inputSHA256\":\"%s\",\"actualSHA256\":\"%s\",\"ownedA64SHA256\":\"%s\",\"derivedSHA256\":\"%s\",\"fpcrModes\":[0,16777216]}\n",
        failures?"false":"true",checks,failures,baseCases,comparedFloats,comparedStatuses,unchanged,assigned,derivedCalls,analyticChecks,
        news.load(),deletes.load(),inputDigest,actualDigest,ownedDigest,derivedDigest);
    return failures?2:0;
}
