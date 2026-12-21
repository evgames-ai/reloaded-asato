#include "MacReverbBInputFixture.hpp"

namespace {
using namespace b_input_test;
unsigned finishCalls=0,doubleCalls=0;
struct Observed {Block right,mono,diffuse;};
Observed run(const Block& inputLeft,const Block& inputRight,float g) {
    auto left=box(),right=box(),mono=box(),diffuse=box();
    left.samples=inputLeft;right.samples=inputRight;
    const auto leftBefore=image(left),diffuseBefore=image(diffuse);
    check(disjoint(&left,sizeof(left),&right,sizeof(right))
          &&disjoint(&left,sizeof(left),&mono,sizeof(mono))
          &&disjoint(&right,sizeof(right),&mono,sizeof(mono))
          &&disjoint(&diffuse,sizeof(diffuse),&left,sizeof(left))
          &&disjoint(&diffuse,sizeof(diffuse),&right,sizeof(right))
          &&disjoint(&diffuse,sizeof(diffuse),&mono,sizeof(mono)),"numeric buffers disjoint");
    const auto expected=finishReference(inputLeft,inputRight,g);
    const auto expectedDiffuse=doubleReference(expected.mono);
    call([&]{math::finishBInputBlock32(mono.samples.data(),left.samples.data(),right.samples.data(),g);return true;});
    ++finishCalls;
    equal(right.samples,expected.right,"all32 Rshared words");
    equal(mono.samples,expected.mono,"prefix24/tail8 mono words");
    check(image(left)==leftBefore&&image(diffuse)==diffuseBefore,"finish changed disjoint/read-only input");
    guards(left);guards(right);guards(mono);guards(diffuse);
    const auto monoBefore=image(mono),rightBefore=image(right);
    call([&]{math::doubleBInputBlock32(diffuse.samples.data(),mono.samples.data());return true;});
    ++doubleCalls;
    equal(diffuse.samples,expectedDiffuse,"all32 doubled mono words");
    check(image(left)==leftBefore&&image(mono)==monoBefore&&image(right)==rightBefore,"double changed input/disjoint blocks");
    guards(left);guards(right);guards(mono);guards(diffuse);
    return {right.samples,mono.samples,diffuse.samples};
}
void grid() {
    for(unsigned p=0;p<24;++p)for(unsigned q:{0u,8u,16u})for(auto g:gainWords) {
        Block left,right;
        for(unsigned i=0;i<32;++i) {
            left[i]=value(corpus[(i+p+q)%24]);
            right[i]=value(corpus[(5*(i+q)+6*p)%24]);
        }
        run(left,right,value(g));
    }
}
void directed(std::uint64_t mode) {
    Block left,right;
    for(bool negative:{false,true}) {
        left.fill(value(negative?0x3f800000:0xbf800000));
        right.fill(value(negative?0xbf800001:0x3f800001));
        const float g=value(0x3f7ffffe);const auto result=run(left,right,g);
        for(unsigned i=0;i<32;++i) {
            check(word(result.right[i])==(negative?0xbf800000u:0x3f800000u),"cancellation Rshared literal");
            check(word(result.mono[i])==(i<24?0u:negative?0x28000000u:0xa8000000u),"literal full32 FMA mask");
            check(word(result.diffuse[i])==(i<24?0u:negative?0x28800000u:0xa8800000u),"literal doubled residual");
        }
        // Fixed wrong-graph controls: fuse every lane, fuse none, or lose
        // pre-shared R. These are independent A64 operations, not mutants run.
        check(word(mul(b_input_test::fma(right[0],g,left[0]),.5f))==(negative?0x28000000u:0xa8000000u),"all-FMA control");
        const float split=mul(add(mul(g,right[0]),left[0]),.5f);
        check(word(split)==0,"no-FMA control");
        check(word(mul(b_input_test::fma(mul(g,right[0]),1.f,left[0]),.5f))==0,"lost-Rlocal control");
    }
    left.fill(value(1));right.fill(value(1));auto tiny=run(left,right,1.f);
    for(unsigned i=0;i<32;++i) {
        check(word(tiny.right[i])==(mode?0u:1u),"tiny Rshared by FP mode");
        check(word(tiny.mono[i])==(mode?0u:1u)&&word(tiny.diffuse[i])==(mode?0u:2u),"sum-before-half literal");
    }
    if(mode==0)check(word(add(mul(value(1),.5f),mul(value(1),.5f)))==0,"wrong separate-halves control");
    left.fill(value(0x80000000));right=left;const auto zero=run(left,right,1.f);
    for(unsigned i=0;i<32;++i)check(word(zero.right[i])==0x80000000u&&word(zero.mono[i])==0x80000000u&&word(zero.diffuse[i])==0x80000000u,"negative-zero literal");
    check(word(add(add(value(0x80000000),0.f),value(0x80000000)))==0,"wrong positive-zero seed control");
    for(bool negative:{false,true}) {
        left.fill(value(negative?0xfeffffff:0x7effffff));
        right.fill(value(negative?0xff7fffff:0x7f7fffff));
        const auto edge=run(left,right,.5f);
        for(unsigned i=0;i<32;++i)check(word(edge.right[i])==(negative?0xfeffffffu:0x7effffffu)
            &&word(edge.mono[i])==(negative?0xfeffffffu:0x7effffffu)
            &&word(edge.diffuse[i])==(negative?0xff7fffffu:0x7f7fffffu),"finite near-max literals");
    }
}
}
int main() {
    try {
        const auto saved=reverb_test::fpcr();
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}) {
            reverb_test::FpScope scope(mode);grid();directed(mode);
        }
        reverb_test::check(reverb_test::fpcr()==saved,"numeric FPCR scope restored");
        reverb_test::check(finishCalls==2028&&doubleCalls==2028,"frozen2028+2028 numeric enumeration");
        std::printf("%u B-input OWN A64 checks;2028finish/2028double; no Original/PCM\n",reverb_test::checks);return 0;
    } catch(const std::exception& e) {std::fprintf(stderr,"%s\n",e.what());return 1;}
}
