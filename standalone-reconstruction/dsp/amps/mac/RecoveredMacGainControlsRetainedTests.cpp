// C++ regression against ALL retained prepared965a numeric-callback records.
// No file input, copied code, mapper, DSP A64 transcription or original calls.
// FPCR/FPSR register control below is OWN test setup, not a DSP implementation.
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
#error The retained local FPCR0/FZ1 profile requires Apple ARM64.
#endif

namespace {
namespace mac=reloaded::dsp::amps::mac;
using reloaded::dsp::GainState;
using reloaded::dsp::GainTiming;
struct InputCase {
    std::uint32_t id,operation,inputBits,reserved;
    std::uint32_t raw[42];
};
struct InputCorpus {std::uint32_t header[8];InputCase cases[64];};
static_assert(sizeof(InputCase)==184&&offsetof(InputCase,raw)==16&&sizeof(InputCorpus)==11808);
static_assert(sizeof(GainState)==12&&sizeof(GainTiming)==8);
#include "MacGainControlsRetainedGolden.inc"
static_assert(sizeof(retainedOutputs)==21504&&sizeof(retainedOutputs[0])==168);

std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,failures=0,records=0,comparedWords=0,changed=0,unchanged=0;
std::uint32_t bits(float value){std::uint32_t word;std::memcpy(&word,&value,4);return word;}
float fromBits(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
std::uint64_t fpcr(){std::uint64_t word;asm volatile("mrs %0,fpcr":"=r"(word));return word;}
std::uint64_t fpsr(){std::uint64_t word;asm volatile("mrs %0,fpsr":"=r"(word));return word;}
void setFpcr(std::uint64_t word){asm volatile("msr fpcr,%0"::"r"(word):"memory");}
void setFpsr(std::uint64_t word){asm volatile("msr fpsr,%0"::"r"(word):"memory");}
struct RestoreFp {
    std::uint64_t mode=fpcr(),status=fpsr();
    ~RestoreFp(){setFpcr(mode);setFpsr(status);}
};
void expect(bool condition,const char* what){
    ++checks;if(!condition){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",what);}
}
template<class T> struct alignas(16) Guarded {
    std::array<std::uint8_t,64> before;
    T value{};
    std::array<std::uint8_t,64> after;
    Guarded(){before.fill(0xc7);after.fill(0x5d);}
    bool intact()const{
        for(auto byte:before)if(byte!=0xc7)return false;
        for(auto byte:after)if(byte!=0x5d)return false;
        return true;
    }
};
using Raw=std::array<std::uint32_t,42>;
static_assert(sizeof(Raw)==168);
template<class T>T field(const std::uint32_t* raw,unsigned offset){
    T value;std::memcpy(&value,reinterpret_cast<const std::uint8_t*>(raw)+offset,sizeof value);return value;
}
template<class T>void store(std::uint32_t* raw,unsigned offset,const T& value){
    std::memcpy(reinterpret_cast<std::uint8_t*>(raw)+offset,&value,sizeof value);
}
std::array<char,65> digest(const void* data,std::size_t bytes){
    std::array<unsigned char,32> hash;CC_SHA256(data,static_cast<CC_LONG>(bytes),hash.data());
    std::array<char,65> hex{};for(unsigned i=0;i<32;++i)std::snprintf(hex.data()+2*i,3,"%02x",hash[i]);return hex;
}
void fixtureIntegrity(){
    const auto inputHash=digest(&retainedInputs,sizeof retainedInputs);
    const auto outputHash=digest(retainedOutputs,sizeof retainedOutputs);
    expect(std::strcmp(inputHash.data(),retainedInputSha)==0,"all embedded input bytes/header/order match frozen corpus SHA");
    expect(std::strcmp(outputHash.data(),retainedPayloadSha)==0,"ALL128embedded original records match retained payload SHA");
    expect(std::strlen(retainedQualificationSha)==64,"retained qualification provenance present");
    constexpr std::uint32_t header[]{0x4343474d,0x31455341,1,64,2,184,128,0};
    expect(std::memcmp(retainedInputs.header,header,sizeof header)==0,"input schema/count/modes/record size exact");
    unsigned groups[2]{};unsigned expectedChanged=0;
    for(unsigned i=0;i<64;++i){const auto& c=retainedInputs.cases[i];
        expect(c.id==i&&c.operation==(i<32?0u:1u)&&c.reserved==0,"exact input case order/operation/reserved");
        if(c.operation<2)++groups[c.operation];
        expect(std::isfinite(fromBits(c.inputBits)),"finite retained input");
        const auto* bytes=reinterpret_cast<const std::uint8_t*>(c.raw);
        for(unsigned j=0;j<0x80;++j)expect(bytes[j]==std::uint8_t(7+13*j),"opaque input pattern retained verbatim");
        for(unsigned j=0x80;j<0xa8;j+=4)expect(std::isfinite(field<float>(c.raw,j)),"finite retained timing/current/target/countdown");
    }
    for(unsigned record=0;record<128;++record)
        expectedChanged+=std::memcmp(retainedInputs.cases[record%64].raw,retainedOutputs[record],168)!=0;
    expect(groups[0]==32&&groups[1]==32,"all32output+32polarity inputs present");
    expect(expectedChanged==82&&128-expectedChanged==46,"original82changed/46unchanged classification retained");
}

void replay(unsigned modeIndex,std::uint64_t mode){
    setFpcr(mode);setFpsr(0);expect(fpcr()==mode,"apply explicit FPCR0/FZ1");
    for(unsigned index=0;index<64;++index){
        const auto& input=retainedInputs.cases[index];
        const unsigned record=64*modeIndex+index,offset=input.operation?0x94:0x80;
        const auto* golden=retainedOutputs[record];
        const bool expectedChange=std::memcmp(input.raw,golden,168)!=0;
        Guarded<GainState> state;state.value=field<GainState>(input.raw,offset+8);
        Guarded<GainTiming> timing;timing.value=field<GainTiming>(input.raw,offset);
        Guarded<Raw> actual;std::memcpy(actual.value.data(),input.raw,168);
        const auto beforeFpcr=fpcr();
        const auto result=input.operation?mac::setMacGainPolarity(state.value,timing.value,fromBits(input.inputBits))
                                          :mac::setMacGainDecibels(state.value,timing.value,fromBits(input.inputBits));
        const auto afterFpcr=fpcr();
        ++records;
        expect(record==records-1&&input.id==index,"exact mode-major/case-major replay order");
        expect(result==(expectedChange?mac::GainControlUpdate::updated:mac::GainControlUpdate::unchanged),"semantic update matches original changed/duplicate branch");
        if(result==mac::GainControlUpdate::updated)++changed;
        if(result==mac::GainControlUpdate::unchanged)++unchanged;
        expect(beforeFpcr==mode&&afterFpcr==mode,"callback leaves caller FPCR unchanged");
        expect(bits(state.value.current)==bits(field<float>(input.raw,offset+8)),"semantic current preserved bitwise");
        expect(std::memcmp(&timing.value,reinterpret_cast<const std::uint8_t*>(input.raw)+offset,8)==0,"both semantic timing fields preserved bitwise");
        // Serialize ALL five typed fields, rather than only permitted stores:
        // an accidental current/timing mutation must also reach the comparison.
        store(actual.value.data(),offset,timing.value);
        store(actual.value.data(),offset+8,state.value);
        const unsigned writable=input.operation?0xa0:0x8c;
        const auto* before=reinterpret_cast<const std::uint8_t*>(input.raw);
        const auto* after=reinterpret_cast<const std::uint8_t*>(actual.value.data());
        bool immutable=true;
        for(unsigned byte=0;byte<168;++byte)
            if(!(expectedChange&&byte>=writable&&byte<writable+8)&&before[byte]!=after[byte])immutable=false;
        expect(immutable,"ALL other raw fields/inactive tuple/opaque bytes preserved, duplicates preserve168B");
        for(unsigned word=0;word<42;++word){
            const bool equal=actual.value[word]==golden[word];++comparedWords;
            expect(equal,"each retained original word matches with zero tolerance");
            if(!equal&&failures<12)std::fprintf(stderr,"record=%u case=%u mode=%08llx word=%u actual=%08x expected=%08x\n",
                record,index,static_cast<unsigned long long>(mode),word,actual.value[word],golden[word]);
        }
        for(unsigned at=0x80;at<0xa8;at+=4)
            expect(std::isfinite(field<float>(actual.value.data(),at)),"finite post-call tuple fields");
        expect(state.intact()&&timing.intact()&&actual.intact(),"typed/raw64B red zones preserved");
    }
}

void* trackedAllocate(std::size_t bytes,std::size_t alignment){
    if(countHeap.load(std::memory_order_relaxed))++news;
    void* pointer=nullptr;
    if(alignment<=alignof(std::max_align_t))pointer=std::malloc(bytes?bytes:1);
    else if(posix_memalign(&pointer,alignment,bytes?bytes:1)!=0)pointer=nullptr;
    if(!pointer)throw std::bad_alloc();return pointer;
}
void trackedFree(void* pointer)noexcept{
    if(pointer&&countHeap.load(std::memory_order_relaxed))++deletes;std::free(pointer);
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
    fixtureIntegrity();
    {
        RestoreFp restore;
        countHeap=true;
        replay(0,0);replay(1,0x01000000);
        countHeap=false;
    }
    expect(fpcr()==incomingFpcr&&fpsr()==incomingFpsr,"test restores incoming FPCR/FPSR");
    expect(records==128&&comparedWords==5376,"ALL128records/5376words compared directly");
    expect(changed==82&&unchanged==46,"all source changed/unchanged outcomes preserved");
    expect(news==0&&deletes==0,"zero C++ new/delete across every retained call");
    fixtureIntegrity(); // also prove embedded inputs/record order remain intact.
    std::printf("{\"passed\":%s,\"checks\":%llu,\"failures\":%llu,\"records\":%llu,\"compared_words\":%llu,\"compared_bytes\":21504,\"changed\":%llu,\"unchanged\":%llu,\"cpp_new\":%llu,\"cpp_delete\":%llu,\"fpcr_modes\":[0,16777216],\"reference_payload_sha256\":\"%s\",\"new_original_calls\":0,\"runtime_file_inputs\":0,\"copied_code\":false,\"scope\":\"retained-prepared965a-physical-gain-controls\"}\n",
        failures?"false":"true",checks,failures,records,comparedWords,changed,unchanged,news.load(),deletes.load(),retainedPayloadSha);
    return failures?1:0;
}
