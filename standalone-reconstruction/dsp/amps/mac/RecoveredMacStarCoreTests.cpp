#include "RecoveredMacStarCore.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>

namespace {
using reloaded::dsp::amps::StarModelData;
using reloaded::dsp::amps::mac::StarCoreState;
using reloaded::dsp::amps::mac::StarNativeControls;
namespace mac = reloaded::dsp::amps::mac;
#include "../StarModelData.inc"
#include "MacStarCoreGolden.inc"
std::atomic<bool> observeHeap{false};
std::atomic<unsigned long long> news{0},deletes{0};
unsigned checks=0,failures=0,matchedSnapshots=0;
void expect(bool ok,const char* message) {
    ++checks;if(!ok){++failures;std::fprintf(stderr,"FAIL %s\n",message);}
}
void hash(const void* data,std::size_t bytes,char (&text)[65]) {
    unsigned char value[32];CC_SHA256(data,static_cast<CC_LONG>(bytes),value);
    for(unsigned i=0;i<32;++i)std::snprintf(text+2*i,3,"%02x",value[i]);
}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void fpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct FpRestore{std::uint64_t value=fpcr();~FpRestore(){fpcr(value);}};
template<class T>struct Guarded {
    std::array<std::uint32_t,16> before{};T value{};std::array<std::uint32_t,16> after{};
    Guarded(){before.fill(0xa5f17b03u);after.fill(0x3940c6feu);}
    bool intact()const {
        for(auto x:before)if(x!=0xa5f17b03u)return false;
        for(auto x:after)if(x!=0x3940c6feu)return false;
        return true;
    }
};
struct Header{char magic[8];std::uint32_t version,cases,blocks,reserved;};
struct Case{std::uint32_t id,warm,inplace,mode;};
struct Block{StarNativeControls controls;std::array<float,32> input;};
static_assert(sizeof(Header)==24&&sizeof(Case)==16&&sizeof(Block)==156&&sizeof(StarCoreState)==5696);
template<class T>T take(std::size_t& at) {
    T value{};const bool fits=at<=sizeof(corpusWords)&&sizeof(T)<=sizeof(corpusWords)-at;
    expect(fits,"embedded corpus bounds");
    if(fits){std::memcpy(&value,reinterpret_cast<const std::uint8_t*>(corpusWords)+at,sizeof(T));at+=sizeof(T);}
    return value;
}
bool finiteState(const StarCoreState& s) {
    std::array<float,1424> words;std::memcpy(words.data(),&s,sizeof(s));
    for(float x:words)if(!std::isfinite(x))return false;return true;
}
void compareSnapshot(unsigned index,unsigned id,unsigned block,unsigned phase,const StarCoreState& state,const std::array<float,32>& audio) {
    std::array<std::uint8_t,5840> bytes{};const std::uint32_t header[]{id,block,phase,0};
    std::memcpy(bytes.data(),header,16);std::memcpy(bytes.data()+16,&state,sizeof(state));std::memcpy(bytes.data()+16+sizeof(state),audio.data(),128);
    char actual[65];hash(bytes.data(),bytes.size(),actual);
    const bool ok=index<std::size(snapshotSha256)&&std::strcmp(actual,snapshotSha256[index])==0;
    expect(ok,"complete state/audio golden snapshot bits");
    if(ok)++matchedSnapshots;
    else std::fprintf(stderr,"snapshot=%u case=%u block=%u phase=%u fpcr=0x%llx actual=%s expected=%s\n",
        index,id,block,phase,static_cast<unsigned long long>(fpcr()),actual,
        index<std::size(snapshotSha256)?snapshotSha256[index]:"OUT_OF_RANGE");
}
} // namespace

void* operator new(std::size_t n){
    if(observeHeap.load(std::memory_order_relaxed))++news;
    if(void* p=std::malloc(n==0?1:n))return p;throw std::bad_alloc();
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(observeHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main() {
    FpRestore restore;
    char modelHash[65];hash(&modelData,sizeof(modelData),modelHash);
    expect(std::strcmp(modelHash,modelSha256)==0,"same immutable 25617-word model");
    // Warm a normal system tanhf call before observing new/delete. Every golden
    // fixture below starts from its explicit stored state, not this warm state.
    StarCoreState warm{};StarNativeControls warmControls{{.5f,.5f,.5f,.5f,.5f,.3f,0.f}};
    expect(mac::updateStarCondition(warmControls,modelData,warm),"own pre-observation conditioner warmup");
    news=0;deletes=0;observeHeap=true;
    unsigned blocks=0;bool canaries=true,finite=true;
    for(const auto mode:{std::uint64_t(0),std::uint64_t(0x01000000)}) {
        fpcr(mode);expect(fpcr()==mode,"explicit FPCR0/FZ1 mode");
        std::size_t offset=0;const auto header=take<Header>(offset);
        expect(std::memcmp(header.magic,"STARMAC1",8)==0&&header.version==1&&header.cases==12&&header.blocks==16&&header.reserved==0,"fixed golden corpus header");
        unsigned snapshot=0;
        for(unsigned caseIndex=0;caseIndex<header.cases;++caseIndex) {
            const auto c=take<Case>(offset);Guarded<StarCoreState> state;state.value=take<StarCoreState>(offset);
            expect(c.id==caseIndex&&c.mode<3&&c.inplace<2&&c.warm<2,"golden native modes/cold-warm/inplace metadata");
            for(unsigned blockIndex=0;blockIndex<header.blocks;++blockIndex) {
                const auto b=take<Block>(offset);Guarded<std::array<float,32>> input,output;input.value=b.input;
                expect(mac::updateStarCondition(b.controls,modelData,state.value),"finite native conditioner accepted");
                expect(fpcr()==mode,"conditioner preserves caller FPCR");
                compareSnapshot(snapshot++,c.id,blockIndex,0,state.value,input.value);
                if(c.inplace)mac::processStarCoreBlock32(input.value.data(),input.value.data(),modelData,state.value);
                else mac::processStarCoreBlock32(input.value.data(),output.value.data(),modelData,state.value);
                expect(fpcr()==mode,"core preserves caller FPCR");
                compareSnapshot(snapshot++,c.id,blockIndex,1,state.value,c.inplace?input.value:output.value);
                if(!c.inplace)expect(std::memcmp(input.value.data(),b.input.data(),128)==0,"out-of-place input unchanged");
                canaries &= state.intact()&&input.intact()&&output.intact();finite &= finiteState(state.value);
                for(float x:c.inplace?input.value:output.value)finite &= std::isfinite(x);
                ++blocks;
            }
        }
        expect(offset==sizeof(corpusWords)&&snapshot==std::size(snapshotSha256),"all fixed corpus records and original snapshot hashes consumed");
    }
    observeHeap=false;
    expect(canaries,"state/audio canaries preserved");expect(finite,"complete state and output finite");
    expect(news==0&&deletes==0,"zero C++ new/delete after preparation");
    hash(&modelData,sizeof(modelData),modelHash);expect(std::strcmp(modelHash,modelSha256)==0,"model bits unchanged");

    // Own pre-mutation guard, additional to the finite original qualification.
    const auto before=warm;
    for(unsigned i=0;i<7;++i)for(float invalid:{std::numeric_limits<float>::infinity(),std::numeric_limits<float>::quiet_NaN()}) {
        auto controls=warmControls;controls[i]=invalid;
        expect(!mac::updateStarCondition(controls,modelData,warm),"nonfinite native control rejected");
        expect(std::memcmp(&before,&warm,sizeof(warm))==0,"invalid control does not partially mutate state");
    }
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"blocks\":%u,\"matched_original_snapshots\":%u,\"fpcr_modes\":[\"0x0\",\"0x01000000\"],\"new\":%llu,\"delete\":%llu,\"canaries\":%s,\"original_executed_by_test\":false,\"source_qualification_sha256\":\"%s\"}\n",
        failures==0?"true":"false",checks,failures,blocks,matchedSnapshots,news.load(),deletes.load(),canaries?"true":"false",sourceQualificationSha256);
    return failures==0?0:1;
}
