#include "RecoveredMacAmpRouting.hpp"
#include <CommonCrypto/CommonDigest.h>
#include <array>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This retained typed-state replay requires Apple ARM64.
#endif
namespace {
namespace mac=reloaded::dsp::amps::mac;
struct ObservedSnapshot {
    unsigned completedFrames;
    std::array<std::uint32_t,17> words;
    std::uint8_t pending;
};
#include "MacAmpRoutingObservedGolden.inc"
std::atomic<bool> countHeap{false};
std::atomic<unsigned long long> newCalls{0},deleteCalls{0};
unsigned checks=0,failures=0,comparedBytes=0,comparedSnapshots=0,blocks=0;
void expect(bool ok,const char* message) {
    ++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}
}
std::uint64_t readFpcr() noexcept {
    std::uint64_t v;asm volatile("mrs %0, fpcr":"=r"(v)::"memory");return v;
}
void writeFpcr(std::uint64_t v) noexcept {asm volatile("msr fpcr, %0"::"r"(v):"memory");}
struct RestoreFp {std::uint64_t incoming=readFpcr();~RestoreFp(){writeFpcr(incoming);}};
float fromBits(std::uint32_t w) noexcept {float f;std::memcpy(&f,&w,4);return f;}
std::uint32_t bits(float f) noexcept {std::uint32_t w;std::memcpy(&w,&f,4);return w;}
void put32(std::uint8_t* p,std::uint32_t w) noexcept {
    for(unsigned i=0;i<4;++i)p[i]=static_cast<std::uint8_t>(w>>(8*i));
}
std::array<std::uint32_t,17> capture(const mac::MacAmpRoutingState& s) noexcept {
    std::array<std::uint32_t,17> w{};
    for(unsigned m=0;m<3;++m) {
        const auto& t=s.fadeTiming[m];const auto& f=s.modelFade[m];
        w[m*5]=bits(t.sampleRate);w[m*5+1]=bits(t.smoothingMilliseconds);
        w[m*5+2]=bits(f.current);w[m*5+3]=bits(f.target);w[m*5+4]=bits(f.remainingSamples);
    }
    w[15]=s.requestedModel;w[16]=s.currentModel;return w;
}
void compare(const mac::MacAmpRoutingState& s,const ObservedSnapshot& expected) {
    const auto actual=capture(s);
    for(unsigned i=0;i<17;++i)expect(actual[i]==expected.words[i],"all17 typed words equal retained observation");
    expect(s.pending==expected.pending,"pending byte equals retained observation");
    comparedBytes+=69;++comparedSnapshots;
}
struct Calls{unsigned count=0;};
void ownIdentityBody(float*,void* context) noexcept {++static_cast<Calls*>(context)->count;}
void run(unsigned mode) {
    writeFpcr(mode);expect(readFpcr()==mode,"explicit own replay FPCR0/FZ1");
    struct GuardedState {
        std::uint64_t before=0x8192abcdef763451ull;
        mac::MacAmpRoutingState state{};
        std::uint64_t after=0xfedcab9876543210ull;
    } guarded;
    struct GuardedAudio {
        std::uint32_t before=0xa7b8c9d0u;
        std::array<float,32> ownSilence{};
        std::uint32_t after=0x0192a3b4u;
    } audio;
    // Caller-prepared numeric fixture from the first retained69B only.
    // Delays/indices/histories are explicit OWN zeros, not observed source fields.
    const auto& entry=observedRoutingSnapshots[0];
    auto& s=guarded.state;
    for(unsigned m=0;m<3;++m) {
        s.fadeTiming[m]={fromBits(entry.words[m*5]),fromBits(entry.words[m*5+1])};
        s.modelFade[m]={fromBits(entry.words[m*5+2]),fromBits(entry.words[m*5+3]),fromBits(entry.words[m*5+4])};
    }
    s.requestedModel=entry.words[15];s.currentModel=entry.words[16];s.pending=entry.pending;
    std::array<Calls,3> calls{};
    const std::array<mac::MacAmpActiveBody32,3> bodies{{
        {ownIdentityBody,&calls[0]},{ownIdentityBody,&calls[1]},{ownIdentityBody,&calls[2]}}};
    countHeap=true;compare(s,entry);
    unsigned next=1;
    for(unsigned frames=32;frames<=256;frames+=32) {
        // No source audio is opened, embedded, reproduced or compared.
        expect(mac::processMacAmpRoutingBlock32(audio.ownSilence.data(),bodies,s),"prepared own routing block accepted");
        ++blocks;expect(readFpcr()==mode,"routing preserves caller FPCR");
        expect(guarded.before==0x8192abcdef763451ull&&guarded.after==0xfedcab9876543210ull,"state canaries");
        expect(audio.before==0xa7b8c9d0u&&audio.after==0x0192a3b4u,"own audio canaries");
        if(next<observedRoutingSnapshots.size()&&frames==observedRoutingSnapshots[next].completedFrames)
            compare(s,observedRoutingSnapshots[next++]);
    }
    expect(next==3,"all fixed retained frame boundaries visited once");
    expect(calls[0].count==8&&calls[1].count==0&&calls[2].count==0,"own identity bodies only follow explicit entrycurrent");
    countHeap=false;
}
bool goldenFingerprint() {
    std::array<std::uint8_t,207> raw{};unsigned at=0;
    for(const auto& s:observedRoutingSnapshots) {
        for(auto w:s.words){put32(raw.data()+at,w);at+=4;}raw[at++]=s.pending;
    }
    unsigned char digest[CC_SHA256_DIGEST_LENGTH];
    CC_SHA256(raw.data(),static_cast<CC_LONG>(raw.size()),digest);
    char hex[65];for(unsigned i=0;i<32;++i)std::snprintf(hex+2*i,3,"%02x",digest[i]);
    return at==207&&std::strcmp(hex,observedRoutingPayloadSha)==0;
}
} // namespace
void* operator new(std::size_t n) {
    if(countHeap.load())++newCalls;
    if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc{};
}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p) noexcept {if(countHeap.load())++deleteCalls;std::free(p);}
void operator delete[](void* p) noexcept {::operator delete(p);}
void operator delete(void* p,std::size_t) noexcept {::operator delete(p);}
void operator delete[](void* p,std::size_t) noexcept {::operator delete(p);}
int main() {
    RestoreFp restore;
    expect(goldenFingerprint(),"retained207B typed payload SHA256");
    expect(observedRoutingSnapshots[0].completedFrames==0
        &&observedRoutingSnapshots[1].completedFrames==128
        &&observedRoutingSnapshots[2].completedFrames==256,"retained frame identities");
    run(0);run(0x01000000u);
    expect(newCalls.load()==0&&deleteCalls.load()==0,"zero new/delete during prepared replay");
    std::printf("{\"passed\":%s,\"checks\":%u,\"failures\":%u,\"snapshots\":%u,\"compared_bytes\":%u,\"own_blocks\":%u,\"new_calls\":%llu,\"delete_calls\":%llu,\"scope\":\"retained SourceAmp typed69B numeric progression only; explicit own prepared state, identity bodies and input; no source audio, constructor, active-route or internal FP claim\"}\n",
        failures?"false":"true",checks,failures,comparedSnapshots,comparedBytes,blocks,newCalls.load(),deleteCalls.load());
    return failures?1:0;
}
