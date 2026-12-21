#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbEarlyArithmetic.hpp"
#include <arm_neon.h>

namespace {
using namespace reverb_test;
namespace math=l::mac::arithmetic;
constexpr std::array<std::uint32_t,24> corpus{{
    0x00000000,0x80000000,0x00000001,0x80000001,0x007fffff,0x807fffff,
    0x00800000,0x80800000,0x30800000,0xb0800000,0x3e800000,0xbe800000,
    0x3f000000,0xbf000000,0x3f800000,0xbf800000,0x3f800001,0xbf800001,
    0x3f7ffffe,0xbf7ffffe,0x3f19999a,0xbf19999a,0x3f19999b,0xbf19999b}};
constexpr std::array<std::uint32_t,9> gains{{
    0x00000000,0x80000000,0x3f000000,0xbf000000,0x3f800000,
    0xbf800000,0x3f19999a,0x3f800001,0x3f7ffffe}};
float fma(float input,float gain,float old)noexcept{
    float result;asm volatile("fmadd %s0,%s1,%s2,%s3":"=w"(result):"w"(input),"w"(gain),"w"(old));return result;
}
float mul(float a,float b)noexcept{float out;asm volatile("fmul %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
float add(float a,float b)noexcept{float out;asm volatile("fadd %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;}
Block scalarReference(const Block& old,const Block& input,float gain){
    Block result;for(unsigned i=0;i<32;++i)result[i]=fma(input[i],gain,old[i]);return result;
}
Block vectorReference(const Block& old,const Block& input,float gain){
    Block result;const auto coefficient=vdupq_n_f32(gain);
    for(unsigned i=0;i<32;i+=4){
        auto accumulator=vld1q_f32(old.data()+i);const auto samples=vld1q_f32(input.data()+i);
        asm volatile("fmla %0.4s,%1.4s,%2.4s":"+w"(accumulator):"w"(samples),"w"(coefficient));
        vst1q_f32(result.data()+i,accumulator);
    }
    return result;
}
void compare(const Block& actual,const Block& expected,const char* label){for(unsigned i=0;i<32;++i)check(word(actual[i])==word(expected[i]),label);}
void broad(){
    for(unsigned phase=0;phase<corpus.size();++phase){
        Block inputL,inputR,initialL,initialR;
        for(unsigned i=0;i<32;++i){
            inputL[i]=value(corpus[(i*5+phase)%corpus.size()]);inputR[i]=value(corpus[(i*7+phase*3+1)%corpus.size()]);
            initialL[i]=value(corpus[(i*11+phase+3)%corpus.size()]);initialR[i]=value(corpus[(i*13+phase*5+7)%corpus.size()]);
        }
        const auto beforeL=image(inputL),beforeR=image(inputR);
        for(auto left:gains)for(auto right:gains){
            const float gainL=value(left),gainR=value(right);
            const auto expectedL=scalarReference(initialL,inputL,gainL),expectedR=scalarReference(initialR,inputR,gainR);
            compare(vectorReference(initialL,inputL,gainL),expectedL,"A64 FMLA/FMADD L differ");
            compare(vectorReference(initialR,inputR,gainR),expectedR,"A64 FMLA/FMADD R differ");
            auto a=audio();a.left=initialL;a.right=initialR;
            call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),gainL,gainR);return true;});
            compare(a.left,expectedL,"Early FMA L differs");compare(a.right,expectedR,"Early FMA R differs");
            check(image(inputL)==beforeL&&image(inputR)==beforeR,"Early FMA wrote tap inputs");canaries(a);
        }
    }
}
void analytic(){
    Block inputL,inputR;inputL.fill(value(0x3f7ffffe));inputR.fill(value(0x3f800001));
    auto a=audio();a.left.fill(-1.f);a.right.fill(value(0xbf800002));
    call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),value(0x3f800001),value(0x3f800001));return true;});
    for(unsigned i=0;i<32;++i)check(word(a.left[i])==0xa8800000u&&word(a.right[i])==0x28800000u,"Early exact rounding witnesses");
    check(word(add(mul(value(0x3f7ffffe),value(0x3f800001)),-1.f))==0u,"Early L split control");
    check(word(add(mul(value(0x3f800001),value(0x3f800001)),value(0xbf800002)))==0u,"Early R split control");canaries(a);
    // Independent sixteen-tap composition: first tap establishes each addend;
    // next tap leaves the analytic residue, and fourteen zeros retain it.
    a=audio();a.left.fill(0.f);a.right.fill(0.f);inputL.fill(-1.f);inputR.fill(value(0xbf800002));
    call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),1.f,1.f);return true;});
    inputL.fill(value(0x3f7ffffe));inputR.fill(value(0x3f800001));
    call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),value(0x3f800001),value(0x3f800001));return true;});
    inputL.fill(0.f);inputR.fill(0.f);
    for(unsigned tap=2;tap<16;++tap)call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),1.f,1.f);return true;});
    for(unsigned i=0;i<32;++i)check(word(a.left[i])==0xa8800000u&&word(a.right[i])==0x28800000u,"Early sixteen-tap residual lost");canaries(a);
    inputL.fill(value(0x80000000));inputR.fill(value(0x80000000));
    a=audio();a.left.fill(0.f);a.right.fill(value(0x80000000));
    call([&]{math::accumulateEarlyTapBlock32(a.left.data(),a.right.data(),inputL.data(),inputR.data(),.5f,.5f);return true;});
    for(unsigned i=0;i<32;++i)check(word(a.left[i])==0&&word(a.right[i])==0x80000000u,"Early positive/negative zero addend graph");canaries(a);
}
}
int main(){try{
    for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){reverb_test::FpScope scope(mode);broad();analytic();}
    std::printf("%u independent OWN A64 FMADD/FMLA Early numeric/zero/rounding checks; no Original/PCM\n",reverb_test::checks);return 0;
}catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}}
