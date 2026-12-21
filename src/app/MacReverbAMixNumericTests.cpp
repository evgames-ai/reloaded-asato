#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbAMix.hpp"

namespace {
using namespace reverb_test;
namespace math=l::mac::arithmetic;
constexpr std::array<std::uint32_t,24> corpus{{
    0x00000000,0x80000000,0x00000001,0x80000001,0x007fffff,0x807fffff,
    0x00800000,0x80800000,0x30800000,0xb0800000,0x3e800000,0xbe800000,
    0x3f000000,0xbf000000,0x3f800000,0xbf800000,0x3f800001,0xbf800001,
    0x3f7ffffe,0xbf7ffffe,0x3f19999a,0xbf19999a,0x3f19999b,0xbf19999b}};
// Literal independent mapping of the four observed scalar FMA publications.
constexpr std::array<bool,32> rightFused{{
    false,false,false,false,false,false,false,true,
    false,false,false,false,false,false,false,true,
    false,false,false,false,false,false,false,true,
    false,false,false,false,false,false,false,true}};
float mul(float a,float b) noexcept {float out;asm volatile("fmul %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
float add(float a,float b) noexcept {float out;asm volatile("fadd %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
float fma(float a,float b,float c) noexcept {float out;asm volatile("fmadd %s0,%s1,%s2,%s3":"=w"(out):"w"(a),"w"(b),"w"(c));return out;}
Block reference(const math::FourTapBlocks& taps,bool right){
    Block out;
    for(unsigned i=0;i<32;++i){
        const float second=mul(taps[1][i],value(0x3f333333));
        const float firstPair=right&&rightFused[i]?fma(taps[0][i],value(0x3f4ccccd),second):add(mul(taps[0][i],value(0x3f4ccccd)),second);
        out[i]=add(add(firstPair,mul(taps[2][i],value(0x3f19999a))),mul(taps[3][i],.5f));
    }
    return out;
}
void broadValues(){
    math::FourTapBlocks taps;
    for(unsigned phase=0;phase<corpus.size();++phase){
        for(unsigned j=0;j<4;++j)for(unsigned i=0;i<32;++i)
            taps[j][i]=value(corpus[(i*(3+2*j)+phase*(1+2*j)+j)%corpus.size()]);
        const auto before=image(taps);
        for(bool right:{false,true}){
            auto a=audio(phase);const auto untouched=image(a.right);const auto expected=reference(taps,right);
            call([&]{math::mixATapBlocks32(a.left.data(),taps,right);return true;});
            for(unsigned i=0;i<32;++i)check(word(a.left[i])==word(expected[i]),"A64 A-tap value graph differs");
            check(image(taps)==before&&image(a.right)==untouched,"A-tap mix wrote disjoint inputs/channel");canaries(a);
        }
    }
}
void analyticPositionsAndZero(){
    math::FourTapBlocks taps{};taps[0].fill(.875f);taps[1].fill(-1.f);
    for(bool right:{false,true}){
        auto a=audio();
        call([&]{math::mixATapBlocks32(a.left.data(),taps,right);return true;});
        for(unsigned i=0;i<32;++i){
            const bool fused=right&&(i==7||i==15||i==23||i==31);
            check(word(a.left[i])==(fused?0x32c00000u:0u),"A-tap exact four-position analytic witness");
        }
        canaries(a);
    }
    volatile float product=.875f*value(0x3f4ccccd);
    volatile float split=product-value(0x3f333333);
    check(word(split)==0,"A-tap unfused analytic control changed");
    for(auto& block:taps)block.fill(value(0x80000000));
    for(bool right:{false,true}){
        auto a=audio();call([&]{math::mixATapBlocks32(a.left.data(),taps,right);return true;});
        for(auto sample:a.left)check(word(sample)==0x80000000u,"A-tap inserted positive-zero arithmetic seed");canaries(a);
    }
    float old=0.f;
    for(auto coefficient:{value(0x3f4ccccd),value(0x3f333333),value(0x3f19999a),.5f})old=add(mul(value(0x80000000),coefficient),old);
    check(word(old)==0,"old generic positive-zero seed witness changed");
}
}
int main(){try{
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){
        reverb_test::FpScope scope(mode);broadValues();analyticPositionsAndZero();
    }
    std::printf("%u independent OWN A64 A-tap graph/mask/signed-zero checks; no Original/PCM\n",reverb_test::checks);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
