#include "RecoveredParameterTarget.hpp"
#include <array>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This instruction comparison requires the qualified Apple ARM64 profile.
#endif

namespace {
std::uint32_t bits(float x) noexcept {std::uint32_t w;std::memcpy(&w,&x,4);return w;}
std::uint64_t fpcr() noexcept {std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x));return x;}
void setFpcr(std::uint64_t x) noexcept {asm volatile("msr fpcr, %0"::"r"(x):"memory");}
struct FpScope {
    const std::uint64_t saved=fpcr();
    ~FpScope() {setFpcr(saved);}
};

// An OWNED instruction transcription, not original bytes or a plugin call.
// Instructions corresponding to prepared965a16608bc..16608d4 run on their
// actual scalar registers; +w prevents compiler folding/reassociation.
__attribute__((noinline)) float instructions(float value,float minimum,float maximum,float interval) noexcept {
    asm volatile(
        "fcmp %s[step], #0.0\n"
        "b.le 1f\n"
        "fsub %s[value], %s[value], %s[minimum]\n"
        "fdiv %s[value], %s[value], %s[step]\n"
        "frinta %s[value], %s[value]\n"
        "fmadd %s[value], %s[value], %s[step], %s[minimum]\n"
        "1:\n"
        "fminnm %s[value], %s[value], %s[maximum]\n"
        "fmaxnm %s[value], %s[minimum], %s[value]\n"
        :[value] "+&w"(value)
        :[minimum] "w"(minimum),[maximum] "w"(maximum),[step] "w"(interval)
        :"cc");
    return value;
}
}

int main(int argc,char** argv) {
    using reloaded::dsp::nativeMacParameterTarget;
    using reloaded::dsp::nativeParameterTarget;
    FpScope restore;
    struct Range {float minimum,maximum,step;};
    constexpr Range ranges[]{{-12,12,.01f},{20,500,.1f},{1000,20000,.1f},
        {0,1,.001f},{0,1,.01f},{16,2500,.1f},{40,240,.1f},
        {-24,24,.1f},{-12,12,0},{0,2,1},{-.5f,.5f,.001f}};
    std::uint64_t checks=0,differentFromWindows=0;
    for(auto mode:std::array<std::uint64_t,2>{{0,0x01000000}}) {
        setFpcr(mode);
        for(const auto& range:ranges) {
            std::uint32_t state=0x61eb6ac5;
            for(unsigned i=0;i<65568;++i) {
                state=1664525u*state+1013904223u;
                float value=range.minimum+float(state>>8)*0x1p-24f*(range.maximum-range.minimum);
                if(i<32) {
                    const float edge=std::array<float,8>{{range.minimum,range.maximum,0.f,
                        (range.minimum+range.maximum)*.5f,range.minimum+range.step*.5f,
                        range.maximum-range.step*.5f,-0.f,range.minimum-range.step}}[i%8];
                    value=i<8?edge:i<16?std::nextafter(edge,-std::numeric_limits<float>::infinity()):
                        i<24?std::nextafter(edge,std::numeric_limits<float>::infinity()):edge;
                }
                const auto result=nativeMacParameterTarget(value,range.minimum,range.maximum,range.step);
                const auto expected=instructions(value,range.minimum,range.maximum,range.step);
                ++checks;
                if(bits(result)!=bits(expected)||fpcr()!=mode) {
                    std::fprintf(stderr,"Mac target differs: input=%a actual=%08x expected=%08x mode=%llx\n",
                        value,bits(result),bits(expected),static_cast<unsigned long long>(mode));return 1;
                }
                differentFromWindows+=bits(result)!=bits(nativeParameterTarget(value,range.minimum,range.maximum,range.step));
            }
        }
        if(bits(nativeMacParameterTarget(0.f,-12.f,12.f,.01f))!=0xb4900000u
           ||bits(nativeMacParameterTarget(96.2f,20.f,500.f,.1f))!=0x42c06667u
           ||bits(nativeParameterTarget(0.f,-12.f,12.f,.01f))!=0u)return 2;
    }
    setFpcr(restore.saved);
    // Equality to the independent instruction sequence is the contract.
    // A difference count against the separate Windows API is descriptive;
    // its min/max signed-zero behavior need not equal a different fixture.
    if(checks!=1442496||differentFromWindows==0) {
        std::fprintf(stderr,"Coverage differs: checks=%llu windows_differences=%llu\n",
            static_cast<unsigned long long>(checks),static_cast<unsigned long long>(differentFromWindows));return 3;
    }
    char summary[512];std::snprintf(summary,sizeof(summary),
        "{\"passed\":true,\"checks\":%llu,\"different_from_windows\":%llu,\"fpcr_modes\":[0,16777216],\"caller_fpcr_restored\":true,\"band_zero_bits\":\"b4900000\",\"hpf_96_2_bits\":\"42c06667\",\"original_executed\":false,\"oracle\":\"owned_instruction_transcription\"}\n",
        static_cast<unsigned long long>(checks),static_cast<unsigned long long>(differentFromWindows));
    if(argc==2) {std::ofstream out(argv[1]);out<<summary;if(!out)return 4;}
    std::fputs(summary,stdout);
}
