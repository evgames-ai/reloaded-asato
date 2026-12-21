// Permanent C++ regression against ALL128retained prepared965a Raw880 states.
// DATA ONLY: no evidence-directory/file input, rawcode, mapper, DSP A64 or
// original execution. Own FPCR/FPSR register control is test setup only.
// The source stores nativeCurrent+linearGain, NOT dB. No original dB claim.
#include "RecoveredMacGainControls.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error Local retained FPCR0/FZ1 profile requires Apple ARM64.
#endif

namespace {
namespace mac=reloaded::dsp::amps::mac;
struct InputCase {std::uint32_t id,inputBits,bias,reserved;std::uint32_t raw[220];};
struct InputCorpus {std::uint32_t header[8];InputCase cases[64];};
static_assert(sizeof(InputCase)==896&&offsetof(InputCase,raw)==16&&sizeof(InputCorpus)==57376);
static_assert(sizeof(mac::StarMasterLinear)==12&&alignof(mac::StarMasterLinear)==4);
#include "MacMasterRetainedGolden.inc"
static_assert(sizeof(retainedOutputs)==112640&&sizeof(retainedOutputs[0])==880&&sizeof(retainedTable)==88);

std::atomic<bool> counting{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,records=0,comparedWords=0;
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float fromBits(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint64_t fpcr(){std::uint64_t value;asm volatile("mrs %0,fpcr":"=r"(value));return value;}
std::uint64_t fpsr(){std::uint64_t value;asm volatile("mrs %0,fpsr":"=r"(value));return value;}
void setFpcr(std::uint64_t value){asm volatile("msr fpcr,%0"::"r"(value):"memory");}
void setFpsr(std::uint64_t value){asm volatile("msr fpsr,%0"::"r"(value):"memory");}
struct RestoreFp {
    std::uint64_t mode=fpcr(),status=fpsr();
    ~RestoreFp(){setFpcr(mode);setFpsr(status);}
};
void expect(bool condition,const char* what){
    ++checks;if(!condition){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",what);}
}
template<class T>T field(const void* raw,unsigned offset){
    T value;std::memcpy(&value,static_cast<const std::uint8_t*>(raw)+offset,sizeof value);return value;
}
template<class T>void store(void* raw,unsigned offset,const T& value){
    std::memcpy(static_cast<std::uint8_t*>(raw)+offset,&value,sizeof value);
}
template<std::size_t N> struct GuardedBytes {
    alignas(16) std::array<std::uint8_t,64+8+N+64> bytes;
    std::uint8_t* value;
    explicit GuardedBytes(unsigned bias):value(bytes.data()+64+bias){bytes.fill(0xa7);}
    bool intact()const{
        const auto start=std::size_t(value-bytes.data());
        for(std::size_t i=0;i<bytes.size();++i)
            if((i<start||i>=start+N)&&bytes[i]!=0xa7)return false;
        return true;
    }
};
std::array<char,65> digest(const void* data,std::size_t bytes){
    std::array<unsigned char,32> hash;CC_SHA256(data,static_cast<CC_LONG>(bytes),hash.data());
    std::array<char,65> text{};for(unsigned i=0;i<32;++i)std::snprintf(text.data()+2*i,3,"%02x",hash[i]);return text;
}
void fixtureIntegrity(){
    const auto inputHash=digest(&retainedInputs,sizeof retainedInputs);
    const auto outputHash=digest(retainedOutputs,sizeof retainedOutputs);
    const auto tableHash=digest(retainedTable,sizeof retainedTable);
    expect(std::strcmp(inputHash.data(),retainedInputSha)==0,"ALL64embedded input records/header/order match frozen SHA");
    expect(std::strcmp(outputHash.data(),retainedOutputSha)==0,"ALL128embedded Raw880 originals match retained payload SHA");
    expect(std::strcmp(tableHash.data(),retainedTableSha)==0,"exact88B table SHA");
    expect(std::strlen(retainedQualificationSha)==64,"retained original qualifier provenance present");
    constexpr std::uint32_t header[]{0x43434d4du,0x31455341u,1,64,2,896,128,0};
    expect(std::memcmp(retainedInputs.header,header,sizeof header)==0,"exact input schema/count/modes/size");
    unsigned biasCounts[2]{};bool covered[11]{};
    for(unsigned i=0;i<64;++i){const auto& c=retainedInputs.cases[i];
        expect(c.id==i&&c.bias==(i%2)*8&&c.reserved==0,"input order/bias/reserved fixed");
        if(c.bias==0)++biasCounts[0];if(c.bias==8)++biasCounts[1];
        const float value=fromBits(c.inputBits);
        expect(std::isfinite(value)&&value>=-.02f&&value<=1.02f,"bounded finite delivered current");
        expect(std::memcmp(reinterpret_cast<const std::uint8_t*>(c.raw)+0x314,retainedTable,88)==0,"every input table exactly frozen");
        expect(field<std::uint32_t>(c.raw,0x28c)==(i%2?0x80000000u:0x3f600000u)
            &&field<std::uint32_t>(c.raw,0x36c)==(i%3?0x40000000u:0x3e000000u),"initial native/linear sentinel bits retained");
        bool opaque=true;const auto* raw=reinterpret_cast<const std::uint8_t*>(c.raw);
        for(unsigned byte=0;byte<880;++byte)
            if(!((byte>=0x28c&&byte<0x290)||(byte>=0x314&&byte<0x370))&&raw[byte]!=std::uint8_t(7+13*byte))opaque=false;
        expect(opaque,"all initial opaque bytes match declared seed");
        unsigned segment=0;
        if(c.inputBits&0x80000000u)segment=1;
        else for(unsigned j=1;j<=10;++j)if(c.inputBits<=retainedTable[2*j]){segment=j;break;}
        covered[segment]=true;
    }
    expect(biasCounts[0]==32&&biasCounts[1]==32,"all32bias0+32bias8 inputs present");
    for(bool flag:covered)expect(flag,"all11planned segment/fallback input classes present");
    for(unsigned record=0;record<128;++record){const auto* original=retainedOutputs[record];
        expect(std::memcmp(reinterpret_cast<const std::uint8_t*>(original)+0x314,retainedTable,88)==0,"every original880B table intact");
        expect(field<std::uint32_t>(original,0x28c)==retainedInputs.cases[record%64].inputBits,"every original native output equals raw input bits");
        expect(std::isfinite(field<float>(original,0x36c)),"every original linear output finite");
    }
}

void replay(unsigned modeIndex,std::uint64_t mode){
    setFpcr(mode);setFpsr(0);expect(fpcr()==mode,"explicit FPCR0/FZ1 applied");
    for(unsigned i=0;i<64;++i){const auto& input=retainedInputs.cases[i];
        const unsigned record=64*modeIndex+i;const auto* original=retainedOutputs[record];
        GuardedBytes<880> raw(input.bias);std::memcpy(raw.value,input.raw,880);
        GuardedBytes<sizeof(mac::StarMasterLinear)> outputStorage(input.bias);
        auto* output=new(outputStorage.value)mac::StarMasterLinear{
            field<float>(input.raw,0x28c),-19.f,field<float>(input.raw,0x36c)};
        expect((reinterpret_cast<std::uintptr_t>(raw.value)&15u)==input.bias
            &&(reinterpret_cast<std::uintptr_t>(output)&15u)==input.bias,"exercise actual raw/semantic bias0/8");
        const auto beforeFpcr=fpcr();
        const bool accepted=mac::macStarMasterLinearFromCurrent(fromBits(input.inputBits),*output);
        const auto afterFpcr=fpcr();++records;
        expect(accepted,"semantic composition accepts each qualified finite input");
        expect(record==records-1&&input.id==i,"exact mode-major/case-major ordering");
        expect(beforeFpcr==mode&&afterFpcr==mode,"composition preserves caller FPCR");
        // Only these two fields are source observables. compensationDecibels
        // is deliberately NOT serialized, compared to original, or certified.
        store(raw.value,0x28c,output->nativeCurrent);
        store(raw.value,0x36c,output->linearGain);
        expect(bits(output->nativeCurrent)==input.inputBits,"nativeCurrent raw bits, including tiny values and signed zero");
        expect(std::isfinite(output->linearGain),"finite linear composition output");
        expect(std::memcmp(raw.value+0x314,retainedTable,88)==0,"all88table bytes preserved");
        bool immutable=true;const auto* before=reinterpret_cast<const std::uint8_t*>(input.raw);
        for(unsigned byte=0;byte<880;++byte)
            if(!((byte>=0x28c&&byte<0x290)||(byte>=0x36c&&byte<0x370))&&before[byte]!=raw.value[byte])immutable=false;
        expect(immutable,"ALL880B outside two4B source stores preserved");
        for(unsigned word=0;word<220;++word){const auto actual=field<std::uint32_t>(raw.value,word*4);
            const bool same=actual==original[word];++comparedWords;
            expect(same,"each retained original word compared directly, zero tolerance");
            if(!same&&failures<12)std::fprintf(stderr,"record=%u case=%u mode=%08llx bias=%u word=%u actual=%08x expected=%08x\n",
                record,i,static_cast<unsigned long long>(mode),input.bias,word,actual,original[word]);
        }
        expect(raw.intact()&&outputStorage.intact(),"all raw880/semantic padding and64B red zones preserved");
    }
}

void* trackedAllocate(std::size_t bytes,std::size_t alignment){
    if(counting.load(std::memory_order_relaxed))++news;
    void* pointer=nullptr;
    if(alignment<=alignof(std::max_align_t))pointer=std::malloc(bytes?bytes:1);
    else if(posix_memalign(&pointer,alignment,bytes?bytes:1)!=0)pointer=nullptr;
    if(!pointer)throw std::bad_alloc();return pointer;
}
void trackedFree(void* pointer)noexcept{
    if(pointer&&counting.load(std::memory_order_relaxed))++deletes;std::free(pointer);
}
} // namespace

void* operator new(std::size_t n){return trackedAllocate(n,alignof(std::max_align_t));}
void* operator new[](std::size_t n){return trackedAllocate(n,alignof(std::max_align_t));}
void* operator new(std::size_t n,std::align_val_t a){return trackedAllocate(n,std::size_t(a));}
void* operator new[](std::size_t n,std::align_val_t a){return trackedAllocate(n,std::size_t(a));}
void* operator new(std::size_t n,const std::nothrow_t&)noexcept{try{return trackedAllocate(n,alignof(std::max_align_t));}catch(...){return nullptr;}}
void* operator new[](std::size_t n,const std::nothrow_t&)noexcept{try{return trackedAllocate(n,alignof(std::max_align_t));}catch(...){return nullptr;}}
void* operator new(std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return trackedAllocate(n,std::size_t(a));}catch(...){return nullptr;}}
void* operator new[](std::size_t n,std::align_val_t a,const std::nothrow_t&)noexcept{try{return trackedAllocate(n,std::size_t(a));}catch(...){return nullptr;}}
void operator delete(void* p)noexcept{trackedFree(p);}
void operator delete[](void* p)noexcept{trackedFree(p);}
void operator delete(void* p,std::size_t)noexcept{trackedFree(p);}
void operator delete[](void* p,std::size_t)noexcept{trackedFree(p);}
void operator delete(void* p,std::align_val_t)noexcept{trackedFree(p);}
void operator delete[](void* p,std::align_val_t)noexcept{trackedFree(p);}
void operator delete(void* p,std::size_t,std::align_val_t)noexcept{trackedFree(p);}
void operator delete[](void* p,std::size_t,std::align_val_t)noexcept{trackedFree(p);}
void operator delete(void* p,const std::nothrow_t&)noexcept{trackedFree(p);}
void operator delete[](void* p,const std::nothrow_t&)noexcept{trackedFree(p);}
void operator delete(void* p,std::align_val_t,const std::nothrow_t&)noexcept{trackedFree(p);}
void operator delete[](void* p,std::align_val_t,const std::nothrow_t&)noexcept{trackedFree(p);}

int main(){
    const auto incomingFpcr=fpcr(),incomingFpsr=fpsr();
    {
        RestoreFp restore;
        fixtureIntegrity();
        if(failures)return 1; // Never replay malformed fixture metadata/bias.
        counting=true;replay(0,0);replay(1,0x01000000);counting=false;
        fixtureIntegrity();
    }
    expect(fpcr()==incomingFpcr&&fpsr()==incomingFpsr,"test restores caller FPCR/FPSR");
    expect(records==128&&comparedWords==28160,"ALL128Raw880/28160words directly compared");
    expect(news==0&&deletes==0,"zero C++new/delete for all retained calls");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"records\":%llu,\"compared_words\":%llu,\"compared_bytes\":112640,\"cpp_new\":%llu,\"cpp_delete\":%llu,\"fpcr_modes\":[0,16777216],\"biases\":[0,8],\"table_bytes\":88,\"reference_payload_sha256\":\"%s\",\"dB_intermediate_original_qualified\":false,\"new_original_calls\":0,\"runtime_file_inputs\":0,\"copied_code\":false,\"scope\":\"retained-prepared965a-master-native-current-and-linear-only\"}\n",
        failures?"false":"true",checks,failures,records,comparedWords,news.load(),deletes.load(),retainedOutputSha);
    return failures?1:0;
}
