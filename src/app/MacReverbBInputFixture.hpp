#pragma once
// Test-only OWN storage and A64 operation oracles. No production helper is
// called to compute an expected sample or history. This header owns allocator
// instrumentation through TestSupport and must never enter the wrapper TU.
#include "MacReverbTestSupport.hpp"
#include "timefx/late/mac/RecoveredMacReverbBInput.hpp"
#include "timefx/tape/mac/RecoveredMacTapeProcessing.hpp"
#include <arm_neon.h>
#include <algorithm>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "B input qualification requires macOS ARM64; no oracle fallback"
#endif

namespace reverb_b_input_test {
using Context=::reloaded::dsp::timefx::late::ReverbProcessingContext;
bool finalPair(float*,float*,float*,std::uint8_t*,Context&) noexcept;
bool algorithm(float*,float*,std::uint8_t*,Context&) noexcept;
}

namespace b_input_test {
using namespace reverb_test;
namespace math=l::mac::arithmetic;
namespace tapeMac=d::timefx::tape::mac;
constexpr std::array<std::uint32_t,24> corpus{{
    0x00000000,0x80000000,0x00000001,0x80000001,0x007fffff,0x807fffff,
    0x00800000,0x80800000,0x30800000,0xb0800000,0x3e800000,0xbe800000,
    0x3f000000,0xbf000000,0x3f800000,0xbf800000,0x3f800001,0xbf800001,
    0x3f7ffffe,0xbf7ffffe,0x3f19999a,0xbf19999a,0x3f19999b,0xbf19999b}};
constexpr std::array<std::uint32_t,14> gainWords{{
    0x00000000,0x80000000,0x00000001,0x80000001,0x00800000,0x80800000,
    0x3f000000,0xbf000000,0x3f7ffffe,0xbf7ffffe,0x3f800000,0xbf800000,
    0x3f800001,0xbf800001}};
constexpr std::array<std::uint32_t,4> bindingG{{0x3f400000,0x3f7ffffe,0xbf000000,0x3f800001}};
constexpr std::array<std::uint32_t,4> realG{{0x3f400000,0x3f7ffffe,0x3f800000,0xbf000000}};
constexpr std::array<std::array<std::uint32_t,2>,4> localScales{{
    {{0x3f200000,0x3f600000}},{{0x3f800001,0x3f7ffffe}},
    {{0xbf400000,0x3f000000}},{{0x3f000000,0xbf000000}}}};
constexpr unsigned bOffset=0x450+0x33ae0;
constexpr unsigned finalFilterOffset=0x2d178,sharedOffset=0x2d1f0;
static_assert(sizeof(l::ReverbProcessingState)==0x92c50);
static_assert(corpus.size()==24&&gainWords.size()==14);

inline float add(float a,float b) noexcept {
    float out;asm volatile("fadd %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;
}
inline float mul(float a,float b) noexcept {
    float out;asm volatile("fmul %s0,%s1,%s2":"=w"(out):"w"(a),"w"(b));return out;
}
inline float fma(float a,float b,float c) noexcept {
    float out;asm volatile("fmadd %s0,%s1,%s2,%s3":"=w"(out):"w"(a),"w"(b),"w"(c));return out;
}
inline float fmsub(float a,float b,float c) noexcept {
    float out;asm volatile("fmsub %s0,%s1,%s2,%s3":"=w"(out):"w"(a),"w"(b),"w"(c));return out;
}
inline float fnmsub(float a,float b,float c) noexcept {
    float out;asm volatile("fnmsub %s0,%s1,%s2,%s3":"=w"(out):"w"(a),"w"(b),"w"(c));return out;
}
inline void equal(const Block& actual,const Block& expected,const char* message) {
    for(unsigned i=0;i<32;++i)check(word(actual[i])==word(expected[i]),message);
}
struct Box {
    std::array<std::uint32_t,4> before;
    Block samples;
    std::array<std::uint32_t,4> after;
};
inline Box box() {
    Box out{};out.before.fill(0x7e13579b);out.after.fill(0x6d2468ac);
    out.samples.fill(value(0x3e123456));return out;
}
inline void guards(const Box& b) {
    for(auto v:b.before)check(v==0x7e13579b,"block prefix guard");
    for(auto v:b.after)check(v==0x6d2468ac,"block suffix guard");
}
struct GuardedState {
    std::array<std::uint32_t,4> before;
    l::ReverbProcessingState state;
    std::array<std::uint32_t,4> after;
};
inline void guards(const GuardedState& s) {
    for(auto v:s.before)check(v==0x54a1b2c3,"state prefix guard");
    for(auto v:s.after)check(v==0x65d4e5f6,"state suffix guard");
}
inline std::uint8_t* bState(l::ReverbProcessingState& s) {return s.bytes.data()+bOffset;}
inline l::LateFilter& finalFilter(l::ReverbProcessingState& s,unsigned c) {
    return at<l::LateFilter>(bState(s),finalFilterOffset+c*60);
}
inline std::unique_ptr<GuardedState> freshState() {
    auto p=std::make_unique<GuardedState>();p->before.fill(0x54a1b2c3);p->after.fill(0x65d4e5f6);
    p->state.bytes.fill(0xa7);return p;
}
inline bool disjoint(const void* a,std::size_t an,const void* b,std::size_t bn) noexcept {
    const auto x=reinterpret_cast<std::uintptr_t>(a),y=reinterpret_cast<std::uintptr_t>(b);
    return x+an<=y||y+bn<=x;
}

struct FinishExpected {Block right,mono;};
inline FinishExpected finishReference(const Block& left,const Block& right,float g) noexcept {
    FinishExpected out;
    for(unsigned i=0;i<32;++i)out.right[i]=mul(g,right[i]);
    for(unsigned i=0;i<24;++i)out.mono[i]=mul(add(out.right[i],left[i]),.5f);
    // Two independent four-lane FMLAs consume saved Rlocal, never Rshared.
    const auto coefficient=vdupq_n_f32(g),half=vdupq_n_f32(.5f);
    for(unsigned i=24;i<32;i+=4) {
        auto acc=vld1q_f32(left.data()+i);const auto r=vld1q_f32(right.data()+i);
        asm volatile("fmla %0.4s,%1.4s,%2.4s":"+w"(acc):"w"(r),"w"(coefficient));
        float32x4_t result;
        asm volatile("fmul %0.4s,%1.4s,%2.4s":"=w"(result):"w"(acc),"w"(half));
        vst1q_f32(out.mono.data()+i,result);
    }
    return out;
}
inline Block doubleReference(const Block& mono) noexcept {
    Block out;
    for(unsigned i=0;i<32;i+=4) {
        const auto input=vld1q_f32(mono.data()+i);float32x4_t result;
        asm volatile("fadd %0.4s,%1.4s,%1.4s":"=w"(result):"w"(input));
        vst1q_f32(out.data()+i,result);
    }
    return out;
}
inline Block filterReference(const Block& input,l::LateFilter& s) noexcept {
    Block out;const auto c=s.coefficients;float z1=s.history[0],z2=s.history[1];
    for(unsigned i=0;i<32;++i) {
        const float x=input[i];
        const float y=fma(x,c[0],z1),first=fma(x,c[1],z2);
        const float next1=fmsub(y,c[3],first);
        const float second=mul(y,c[4]),next2=fnmsub(x,c[2],second);
        out[i]=y;z1=next1;z2=next2;
    }
    s.history[0]=z1;s.history[1]=z2;
    for(auto& sample:out)sample=mul(s.scale,sample);
    return out;
}
inline void seedRealFilter(l::LateFilter& f,unsigned p,unsigned channel) {
    f.sampleRate=value(0x7fc01234);f.frequency=value(0xff800000);
    f.q=value(0x7fc05678);f.gain=value(0x7fc09abc);f.type=0xface1234+channel;
    f.scale=value(localScales[p%4][channel]);
    f.coefficients=channel?std::array<float,5>{{.625f+float(p)*0x1p-13f,-.0625f,.03125f,-.125f,.0625f}}
                          :std::array<float,5>{{.5f+float(p)*0x1p-12f,.125f,-.0625f,.125f,-.03125f}};
    // Cast each residue BEFORE signed subtraction, as frozen. At p0:
    // Lz1=-3/512,Lz2=Rz1=-2/1024,Rz2=+3/512. Unary float negation
    // makes Rz2=-0 at p3/p10, explicitly fixed by the Root clarification.
    const int seven=int(p%7)-3,five=int(p%5)-2;
    f.history={{channel?float(five)*0x1p-10f:float(seven)*0x1p-9f,
                channel?-float(seven)*0x1p-9f:float(five)*0x1p-10f,
                value(0x7fc10001+channel),value(0xff800000)}};
}
inline std::unique_ptr<GuardedState> realFixture(unsigned p,std::uint32_t g) {
    auto out=freshState();for(unsigned c=0;c<2;++c)seedRealFilter(finalFilter(out->state,c),p,c);
    at<float>(bState(out->state),sharedOffset)=value(g);return out;
}
inline void realInputs(GuardedAudio& a,unsigned p,unsigned warm) {
    for(unsigned i=0;i<32;++i) {
        a.left[i]=value(corpus[(7*i+p+warm)%24]);
        a.right[i]=value(corpus[(11*i+3*p+warm)%24]);
    }
}
struct PairExpected {Block left,right,mono;};
inline PairExpected finalPairReference(l::ReverbProcessingState& state,const GuardedAudio& a) noexcept {
    auto left=filterReference(a.left,finalFilter(state,0));
    const float g=at<float>(bState(state),sharedOffset);
    for(auto& sample:left)sample=mul(g,sample);
    const auto right=filterReference(a.right,finalFilter(state,1));
    const auto out=finishReference(left,right,g);return {left,out.right,out.mono};
}
inline void compareState(const GuardedState& a,const GuardedState& expected) {
    guards(a);check(std::memcmp(&a.state,&expected.state,sizeof(a.state))==0,
                    "whole0x92c50 state differs outside four expected history words");
}
} // namespace b_input_test
