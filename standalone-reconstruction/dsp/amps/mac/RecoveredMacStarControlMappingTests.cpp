#include "RecoveredMacStarControlMapping.hpp"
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
#error These OWNED instruction comparisons require Apple ARM64.
#endif

namespace {
using reloaded::dsp::amps::StarControls;
using reloaded::dsp::amps::mac::StarNativeControls;
namespace mac=reloaded::dsp::amps::mac;
#include "MacStarControlMappingGolden.inc"
std::atomic<bool> countHeap{false};std::atomic<unsigned long long> news{0},deletes{0};
unsigned long long checks=0,numerical=0,failures=0;
std::uint32_t bits(float x){std::uint32_t w;std::memcpy(&w,&x,4);return w;}
float fromBits(std::uint32_t w){float x;std::memcpy(&x,&w,4);return x;}
std::uint64_t fpcr(){std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void setFpcr(std::uint64_t x){asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct FpRestore{std::uint64_t value=fpcr();~FpRestore(){setFpcr(value);}};
void expect(bool ok,const char* message){++checks;if(!ok){++failures;if(failures<12)std::fprintf(stderr,"FAIL %s\n",message);}}

// OWNED textual instruction transcription of16c54b0..5504. No target bytes,
// address call, receiver object, constructor, plugin or new runtime oracle.
__attribute__((noinline)) float gainA64(float value) {
    float x0,y0,x1,y1,dx,dy;
    const float zero=0.f,tenth=fromBits(0x3dcccccd),fifth=fromBits(0x3e4ccccd),one=1.f;
    asm volatile(
        "fcmp %s[v], %s[mid]\n"
        "b.le 1f\n"
        "fcmp %s[v], %s[one]\n"
        "b.gt 3f\n"
        "fmov %s[x0], %s[mid]\n"
        "fmov %s[y0], %s[mid]\n"
        "fmov %s[x1], %s[one]\n"
        "fmov %s[y1], %s[one]\n"
        "b 2f\n"
        "1:\n"
        "fmov %s[x0], %s[zero]\n"
        "fmov %s[y0], %s[tenth]\n"
        "fmov %s[x1], %s[mid]\n"
        "fmov %s[y1], %s[mid]\n"
        "2:\n"
        "fsub %s[dx], %s[x1], %s[x0]\n"
        "fsub %s[dy], %s[y1], %s[y0]\n"
        "fsub %s[v], %s[v], %s[x0]\n"
        "fmul %s[v], %s[v], %s[dy]\n"
        "fdiv %s[v], %s[v], %s[dx]\n"
        "fadd %s[v], %s[v], %s[y0]\n"
        "b 4f\n"
        "3: fmov %s[v], %s[one]\n"
        "4:\n"
        :[v] "+&w"(value),[x0] "=&w"(x0),[y0] "=&w"(y0),[x1] "=&w"(x1),[y1] "=&w"(y1),[dx] "=&w"(dx),[dy] "=&w"(dy)
        :[zero] "w"(zero),[tenth] "w"(tenth),[mid] "w"(fifth),[one] "w"(one):"cc");
    return value;
}

// OWNED A64 search over the independently reconstructed source22-word table;
// source16c58a8..59a0 compares upper x>=v then multiplies before division.
__attribute__((noinline)) float masterA64(float value,const float* points) {
    std::uintptr_t cursor,count;float upper,x0,y0,y1;
    asm volatile(
        "mov %[cursor], %[base]\n"
        "mov %[count], #1\n"
        "1: ldr %s[upper], [%[cursor], #8]\n"
        "fcmp %s[upper], %s[v]\n"
        "b.ge 2f\n"
        "add %[cursor], %[cursor], #8\n"
        "add %[count], %[count], #1\n"
        "cmp %[count], #11\n"
        "b.lo 1b\n"
        "ldr %s[v], [%[cursor], #4]\n"
        "b 3f\n"
        "2: ldp %s[x0], %s[y0], [%[cursor]]\n"
        "ldr %s[y1], [%[cursor], #12]\n"
        "fsub %s[upper], %s[upper], %s[x0]\n"
        "fsub %s[y1], %s[y1], %s[y0]\n"
        "fsub %s[v], %s[v], %s[x0]\n"
        "fmul %s[v], %s[y1], %s[v]\n"
        "fdiv %s[v], %s[v], %s[upper]\n"
        "fadd %s[v], %s[v], %s[y0]\n"
        "3:\n"
        :[v] "+&w"(value),[cursor] "=&r"(cursor),[count] "=&r"(count),[upper] "=&w"(upper),[x0] "=&w"(x0),[y0] "=&w"(y0),[y1] "=&w"(y1)
        :[base] "r"(points):"cc","memory");
    return value;
}
bool scalarCheck(float input,const std::array<float,22>& points,std::uint64_t mode) {
    float gain=17.f,db=19.f;
    const bool accepted=mac::starGainTargetFromPhysical(input,gain)&&mac::starMasterCompensationDecibels(input,db);
    const auto expectedGain=gainA64(input),expectedDb=masterA64(input,points.data());numerical+=2;
    const bool ok=accepted&&bits(gain)==bits(expectedGain)&&bits(db)==bits(expectedDb)&&fpcr()==mode;
    expect(ok,"source-ordered C++ matches independent OWNED A64 transcription");
    if(!ok&&failures<12)std::fprintf(stderr,"v=%08x gain=%08x/%08x db=%08x/%08x fpcr=%llx\n",bits(input),bits(gain),bits(expectedGain),bits(db),bits(expectedDb),static_cast<unsigned long long>(fpcr()));
    return ok;
}
} // namespace

void* operator new(std::size_t n){if(countHeap.load(std::memory_order_relaxed))++news;if(void* p=std::malloc(n==0?1:n))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(countHeap.load(std::memory_order_relaxed))++deletes;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}
void operator delete(void* p,std::size_t)noexcept{::operator delete(p);}
void operator delete[](void* p,std::size_t)noexcept{::operator delete(p);}

int main() {
    FpRestore restore;std::array<float,22> points;std::memcpy(points.data(),sourceMasterWords,sizeof(points));
    news=0;deletes=0;countHeap=true;
    for(const std::uint64_t mode:{std::uint64_t(0),std::uint64_t(0x01000000)}) {
        setFpcr(mode);expect(fpcr()==mode,"set FPCR0/FZ1");
        for(const auto& golden:staticGolden) {
            const float input=fromBits(golden.input);float gain=0.f,db=0.f;
            expect(mac::starGainTargetFromPhysical(input,gain)&&bits(gain)==golden.gain,"static binary32 gain vector");
            expect(mac::starMasterCompensationDecibels(input,db)&&bits(db)==golden.decibels,"static binary32 master dB vector");
            if(!scalarCheck(input,points,mode))break;
        }
        std::uint32_t random=0x5e137a09u;
        for(unsigned i=0;i<262144&&failures==0;++i) {
            random=1664525u*random+1013904223u;float input;
            if(i%3==0)input=fromBits(random%0x3f800001u);
            else if(i%3==1)input=float(random>>8)*0x1p-24f;
            else {
                const auto knot=sourceMasterWords[2*((random>>8)%11)];
                const auto delta=int(random%3)-1;
                const auto adjusted=static_cast<std::int64_t>(knot)+delta;
                input=fromBits(adjusted<0?0u:adjusted>0x3f800000?0x3f800000u:static_cast<std::uint32_t>(adjusted));
            }
            scalarCheck(input,points,mode);
        }
        // Independent channel tags exercise field order. Mode is delivered raw;
        // fractional values are not quantized by these mapping callbacks.
        StarControls controls;controls.gain=.4f;controls.master=.3f;controls.treble=.2f;
        controls.middle=.6f;controls.bass=.8f;controls.presence=.9f;
        for(float rawMode:{0.f,1.f,2.f,1.25f}) {
            controls.mode=rawMode;StarNativeControls target{};
            expect(mac::starNativeTargetsFromControls(controls,target),"seven physical controls accepted");
            const StarNativeControls expected{{gainA64(.4f),.2f,.6f,.8f,.9f,.3f,rawMode}};
            expect(std::memcmp(target.data(),expected.data(),sizeof(target))==0,"gain/treble/mid/bass/presence/master/raw-mode target order");
        }
        const float invalids[]{std::numeric_limits<float>::quiet_NaN(),std::numeric_limits<float>::infinity(),-std::numeric_limits<float>::infinity(),-.125f,2.125f};
        for(float invalid:invalids) {
            float gain=fromBits(0x7fc12345),db=fromBits(0x7fc54321);
            expect(!mac::starGainTargetFromPhysical(invalid,gain)&&bits(gain)==0x7fc12345,"gain invalid input before output mutation");
            expect(!mac::starMasterCompensationDecibels(invalid,db)&&bits(db)==0x7fc54321,"master invalid input before output mutation");
        }
        constexpr float StarControls::*members[]{&StarControls::gain,&StarControls::master,&StarControls::treble,&StarControls::middle,&StarControls::bass,&StarControls::presence,&StarControls::mode};
        for(auto member:members)for(float invalid:invalids) {
            auto bad=controls;bad.*member=invalid;StarNativeControls target{{11,12,13,14,15,16,17}};const auto before=target;
            expect(!mac::starNativeTargetsFromControls(bad,target),"invalid field rejected across all seven controls");
            expect(std::memcmp(target.data(),before.data(),sizeof(target))==0,"seven-target output unchanged on invalid field");
        }
        expect(fpcr()==mode,"mapping preserves caller FPCR");
    }
    countHeap=false;expect(news==0&&deletes==0,"zero C++ new/delete in mapping tests");
    std::printf("{\"passed\":%s,\"checks\":%llu,\"numeric_comparisons\":%llu,\"failures\":%llu,\"new\":%llu,\"delete\":%llu,\"fpcr_modes\":[0,16777216],\"qualification\":\"source_static_and_owned_a64_transcription\",\"original_executed\":false}\n",failures==0?"true":"false",checks,numerical,failures,news.load(),deletes.load());
    return failures==0?0:1;
}
