// Independent OWN A64 arithmetic witnesses. No Source bytes/address calls,
// original runtime, production helper as oracle, or expected PCM.
#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbArithmetic.hpp"
#include <algorithm>

namespace {
using namespace reverb_test;
namespace math=l::mac::arithmetic;
constexpr std::array<std::uint32_t,24> corpus{{
    0x00000000,0x80000000,0x00000001,0x80000001,0x007fffff,0x807fffff,
    0x00800000,0x80800000,0x30800000,0xb0800000,0x3e800000,0xbe800000,
    0x3f000000,0xbf000000,0x3f800000,0xbf800000,0x3f800001,0xbf800001,
    0x3f7ffffe,0xbf7ffffe,0x3f19999a,0xbf19999a,0x3f19999b,0xbf19999b}};
constexpr std::array<std::uint32_t,9> coefficients{{
    0,0x80000000,1,0x80000001,0x00800000,0x3f000000,0xbf000000,0x3f19999a,0x3f7ffffe}};
float a64Fma(float a,float b,float c) noexcept {
    float result;asm volatile("fmadd %s0,%s1,%s2,%s3":"=w"(result):"w"(a),"w"(b),"w"(c));return result;
}
float a64Fmsub(float a,float b,float c) noexcept {
    float result;asm volatile("fmsub %s0,%s1,%s2,%s3":"=w"(result):"w"(a),"w"(b),"w"(c));return result;
}
// Reexpress the captured modread's integer and FP instruction graphs in an
// OWN loop. The descriptor is passed as values; no candidate function is used.
__attribute__((noinline)) void a64Modread(float* output,const l::LateRing& ring,
        std::int32_t delay,float previous,float next) noexcept {
    std::uintptr_t index;std::int32_t base,j,j1,quotient;
    float step,integral,fraction,a,b,difference,result,modulation=previous;
    const float inverse32=.03125f;
    asm volatile(
        "fsub %s[step],%s[next],%s[modulation]\n"
        "fmul %s[step],%s[step],%s[inverse]\n"
        "add %w[base],%w[write],%w[size]\n"
        "sub %w[base],%w[base],%w[delay]\n"
        "mov %[index],#0\n"
        "1: frintm %s[integral],%s[modulation]\n"
        "fsub %s[fraction],%s[modulation],%s[integral]\n"
        "fcvtms %w[j],%s[modulation]\n"
        "fadd %s[modulation],%s[modulation],%s[step]\n"
        "add %w[j1],%w[base],%w[index]\n"
        "sub %w[j],%w[j1],%w[j]\n"
        "add %w[j1],%w[j],#1\n"
        "sdiv %w[quotient],%w[j1],%w[size]\n"
        "msub %w[j1],%w[quotient],%w[size],%w[j1]\n"
        "sdiv %w[quotient],%w[j],%w[size]\n"
        "msub %w[j],%w[quotient],%w[size],%w[j]\n"
        "ldr %s[b],[%[ring],%w[j1],sxtw #2]\n"
        "ldr %s[a],[%[ring],%w[j],sxtw #2]\n"
        "fsub %s[difference],%s[a],%s[b]\n"
        "fmadd %s[result],%s[difference],%s[fraction],%s[b]\n"
        "str %s[result],[%[output],%[index],lsl #2]\n"
        "add %[index],%[index],#1\n"
        "cmp %[index],#32\n"
        "b.ne 1b\n"
        :[index]"=&r"(index),[base]"=&r"(base),[j]"=&r"(j),[j1]"=&r"(j1),
         [quotient]"=&r"(quotient),[step]"=&w"(step),[integral]"=&w"(integral),
         [fraction]"=&w"(fraction),[a]"=&w"(a),[b]"=&w"(b),
         [difference]"=&w"(difference),[result]"=&w"(result),[modulation]"+&w"(modulation)
        :[next]"w"(next),[inverse]"w"(inverse32),[write]"r"(ring.writeIndex),
         [size]"r"(ring.size),[delay]"r"(delay),[ring]"r"(ring.samples),[output]"r"(output)
        :"cc","memory");
}
void equal(const Block& actual,const Block& expected){
    for(unsigned i=0;i<32;++i)check(word(actual[i])==word(expected[i]),"numeric block differs from independent OWN A64");
}
void patterns(Block& a,Block& b,Block& input,unsigned phase){
    for(unsigned i=0;i<32;++i){
        input[i]=value(corpus[(i*7+phase)%corpus.size()]);
        a[i]=value(corpus[(i*11+phase*3)%corpus.size()]);
        b[i]=value(corpus[(i*5+phase*7)%corpus.size()]);
    }
}
void accumulatorAndFeedback(){
    for(unsigned phase=0;phase<corpus.size();++phase){
        Block beforeA,beforeB,input;patterns(beforeA,beforeB,input,phase);const auto inputBytes=image(input);
        for(bool subtract:{false,true}){
            auto guarded=audio();guarded.left=beforeA;const auto right=image(guarded.right);Block expected;
            for(unsigned i=0;i<32;++i)expected[i]=subtract?a64Fmsub(input[i],value(0x3f19999a),beforeA[i]):a64Fma(input[i],value(0x3f19999a),beforeA[i]);
            call([&]{math::pointSixAccumulateBlock32(guarded.left.data(),input.data(),subtract);return true;});
            equal(guarded.left,expected);check(image(guarded.right)==right&&image(input)==inputBytes,"accumulator changed disjoint input/channel");canaries(guarded);
        }
        for(auto bits:coefficients){
            const float coefficient=value(bits);auto guarded=audio();guarded.left=beforeA;guarded.right=beforeB;
            Block expectedA,expectedB;
            for(unsigned i=0;i<32;++i){expectedA[i]=a64Fma(beforeA[i],coefficient,input[i]);expectedB[i]=a64Fma(coefficient,beforeB[i],input[i]);}
            call([&]{math::feedbackPairBlock32(guarded.left.data(),guarded.right.data(),input.data(),coefficient);return true;});
            equal(guarded.left,expectedA);equal(guarded.right,expectedB);canaries(guarded);
            guarded.left=beforeA;const auto right=image(guarded.right);
            call([&]{math::feedbackBlock32(guarded.left.data(),input.data(),coefficient);return true;});
            equal(guarded.left,expectedA);check(image(guarded.right)==right&&image(input)==inputBytes,"feedback changed disjoint input/channel");canaries(guarded);
        }
    }
}
void oscillatorGrid(){
    for(auto x:corpus)for(auto y:corpus)for(auto increment:coefficients){
        const auto expectedX=a64Fmsub(value(y),value(increment),value(x));
        const auto expectedY=a64Fma(expectedX,value(increment),value(y));
        math::OscillatorPair actual{};
        call([&]{actual=math::oscillatorStep(value(x),value(y),value(increment));return true;});
        check(word(actual.x)==word(expectedX)&&word(actual.y)==word(expectedY),"oscillator next pair differs from OWN A64");
    }
}
void modulatedRings(){
    const float tiny=value(1);
    const std::array<std::array<float,2>,7> endpoints{{{{0,0}},{{.5f,.5f}},{{-.5f,-.5f}},{{-1.75f,1.25f}},{{1.75f,-1.25f}},{{tiny,tiny}},{{-tiny,-tiny}}}};
    unsigned fixture=0;
    for(unsigned size:{64u,97u,128u})for(unsigned write:{0u,size-4,size-1})for(unsigned delay:{0u,5u,31u})for(auto ends:endpoints){
        std::array<float,128> samples;
        for(unsigned i=0;i<samples.size();++i)samples[i]=value(corpus[(i*7+fixture*3)%corpus.size()]);
        l::LateRing ring{write,size,samples.data()};const auto before=image(samples);const auto descriptor=image(ring);
        auto guarded=audio(fixture++);const auto right=image(guarded.right);Block expected;
        a64Modread(expected.data(),ring,std::int32_t(delay),ends[0],ends[1]);
        call([&]{math::modulatedRingBlock32(guarded.left.data(),ring,std::int32_t(delay),ends[0],ends[1]);return true;});
        equal(guarded.left,expected);canaries(guarded);
        check(image(samples)==before&&image(ring)==descriptor&&image(guarded.right)==right,"modread mutated ring/descriptor/disjoint channel");
    }
}
void analyticWitnesses(){
    const float a=value(0x3f800001),opposite=-1.f,half=.5f;
    std::array<float,64> samples{};samples[8]=a;samples[9]=opposite;l::LateRing ring{16,64,samples.data()};
    Block current,legacy;
    call([&]{math::modulatedRingBlock32(current.data(),ring,8,half,half);return true;});
    l::readModulatedLateRingBlock32(legacy.data(),ring,8,half,half);
    check(word(current[0])==word(0.f)&&word(legacy[0])==word(0x1p-24f),"modulation analytic CF-vs-PE witness lost");
    auto pair=math::oscillatorStep(1.f,a,value(0x3f7ffffe));
    check(word(pair.x)==word(0x1p-46f),"oscillator X analytic witness");
    volatile float oldProduct=a*value(0x3f7ffffe);volatile float oldX=1.f-oldProduct;
    check(word(oldX)==word(0.f),"oscillator X split control not zero");
    pair=math::oscillatorStep(0x1p-22f,-1.f,value(0x3f7ffffe));
    check(word(pair.x)==0x3f800001&&word(pair.y)==word(-0x1p-46f),"oscillator Y analytic witness");
    volatile float oldYProduct=pair.x*value(0x3f7ffffe);volatile float oldY=oldYProduct-1.f;
    check(word(oldY)==word(0.f),"oscillator Y split control not zero");
    Block input,destination;input.fill(a);destination.fill(-1.f);
    math::feedbackBlock32(input.data(),destination.data(),value(0x3f7ffffe));
    for(auto sample:input)check(word(sample)==word(-0x1p-46f),"feedback analytic residual");
    for(bool subtract:{false,true}){
        input.fill(a);destination.fill(value(subtract?0x3f19999b:0xbf19999b));
        const float residual=(subtract?-838861.f:838861.f)*0x1p-46f;
        math::pointSixAccumulateBlock32(destination.data(),input.data(),subtract);
        for(auto sample:destination)check(word(sample)==word(residual),"point-six analytic residual");
        volatile float product=value(0x3f19999a)*a;
        volatile float split=subtract?value(0x3f19999b)-product:product+value(0xbf19999b);
        check(word(split)==word(0.f),"point-six split witness not zero");
    }
}
}
int main(){
    try{
        for(auto mode:{std::uint64_t{0},std::uint64_t{1}<<24}){
            reverb_test::FpScope scope(mode);analyticWitnesses();accumulatorAndFeedback();oscillatorGrid();modulatedRings();
        }
        std::printf("%u independent OWN A64/RNE-FZ and analytic Reverb arithmetic checks; no Original or PCM\n",reverb_test::checks);return 0;
    }catch(const std::exception& e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
