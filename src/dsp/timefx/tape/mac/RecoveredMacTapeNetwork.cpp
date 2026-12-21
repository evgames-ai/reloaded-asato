#include "RecoveredMacTapeNetwork.hpp"
#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Tape neural numerical proposal requires Apple ARM64;no fallback"
#endif
#include <arm_neon.h>
#include <cstdint>
#include <cstring>
#include <initializer_list>
#include <limits>

namespace reloaded::dsp::timefx::tape::mac {
namespace {
using V=float32x4_t;
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
float literal(std::uint32_t bits) noexcept {float x;std::memcpy(&x,&bits,4);return x;}
bool finite(float value) noexcept {std::uint32_t w;std::memcpy(&w,&value,4);return (w&0x7f800000u)!=0x7f800000u;}
bool environment() noexcept {std::uint64_t w;asm volatile("mrs %0, fpcr":"=r"(w)::"memory");return w==0||w==(std::uint64_t{1}<<24);}
V load(const Float4& a) noexcept {return vld1q_f32(a.data());}
Float4 words(V a) noexcept {Float4 r;vst1q_f32(r.data(),a);return r;}
V broadcast(float a) noexcept {return vdupq_n_f32(a);}
V constant(std::uint32_t a) noexcept {return broadcast(literal(a));}
template<class A> bool finiteRange(const A& a) noexcept {for(const auto x:a)if(!finite(x))return false;return true;}
bool finiteModel(const NetworkModel& m) noexcept {
    for(const auto& x:m.firstInput)for(const auto& a:x)if(!finiteRange(a))return false;
    for(const auto* tensor:{&m.firstRecurrent,&m.secondInput,&m.secondRecurrent})
        for(const auto& x:*tensor)for(const auto& a:x)if(!finiteRange(a))return false;
    for(const auto& a:m.betweenStages)if(!finiteRange(a))return false;
    if(!finiteRange(m.finalProjection))return false;
    for(const auto& layer:m.auxiliary)for(const auto& a:layer)if(!finiteRange(a))return false;
    for(const auto& layer:m.bias)for(const auto& a:layer)if(!finiteRange(a))return false;
    return true;
}
struct Math {
    bool valid=true;
    V checked(V a) noexcept {if(!finiteRange(words(a)))valid=false;return a;}
    V mul(V a,V b) noexcept {V r;asm volatile("fmul %0.4s, %1.4s, %2.4s":"=w"(r):"w"(a),"w"(b):"memory");return checked(r);}
    V add(V a,V b) noexcept {V r;asm volatile("fadd %0.4s, %1.4s, %2.4s":"=w"(r):"w"(a),"w"(b):"memory");return checked(r);}
    V fma(V a,V b,V c) noexcept {asm volatile("fmla %0.4s, %1.4s, %2.4s":"+w"(c):"w"(a),"w"(b):"memory");return checked(c);}
    V mls(V c,V a,V b) noexcept {asm volatile("fmls %0.4s, %1.4s, %2.4s":"+w"(c):"w"(a),"w"(b):"memory");return checked(c);}
    V maximum(V a,V b) noexcept {V r;asm volatile("fmax %0.4s, %1.4s, %2.4s":"=w"(r):"w"(a),"w"(b):"memory");return checked(r);}
    V minimum(V a,V b) noexcept {V r;asm volatile("fmin %0.4s, %1.4s, %2.4s":"=w"(r):"w"(a),"w"(b):"memory");return checked(r);}
    V recps(V a,V b) noexcept {V r;asm volatile("frecps %0.4s, %1.4s, %2.4s":"=w"(r):"w"(a),"w"(b):"memory");return checked(r);}
    float sumAdjacent(V products) noexcept {
        V pair;asm volatile("faddp %0.4s, %1.4s, %1.4s":"=w"(pair):"w"(products):"memory");checked(pair);
        float result;asm volatile("faddp %s0, %1.2s":"=w"(result):"w"(pair):"memory");
        if(!finite(result))valid=false;return result;
    }
};
V dot4(Math& math,const std::array<Float4,4>& matrix,const Float4& x) noexcept {
    V sum=math.mul(load(matrix[0]),broadcast(x[0]));
    for(unsigned k=1;k<4;++k)sum=math.fma(load(matrix[k]),broadcast(x[k]),sum);
    return sum;
}
bool activation(Math& math,V pre,bool gate,V& result) noexcept {
    if(!math.valid)return false;
    const V half=constant(0x3f000000u);
    V x=gate?math.mul(pre,half):pre;
    x=math.maximum(x,constant(0xc1000000u));x=math.minimum(x,constant(0x41000000u));
    const V square=math.mul(x,x);
    V p=math.fma(constant(0x36616fadu),square,constant(0x3b0cc353u));
    p=math.fma(square,p,constant(0x3df8e2a6u));p=math.fma(square,p,constant(0x3f7fff38u));
    V den=math.fma(constant(0x3906fbc3u),square,constant(0x3ca7961cu));
    den=math.fma(square,den,constant(0x3ee8de5cu));den=math.fma(square,den,constant(0x3f800000u));
    if(!math.valid)return false;
    Float4 e0;
    if(!reciprocalEstimate4(words(den),e0))return false;
    const V first=math.recps(den,load(e0));
    const V e1=math.mul(first,load(e0));
    const V second=math.recps(den,e1);
    if(gate){V tail=math.mul(x,half);tail=math.mul(tail,e1);tail=math.mul(second,tail);result=math.fma(p,tail,half);}
    else{V tail=math.mul(x,e1);tail=math.mul(tail,p);result=math.mul(second,tail);}
    return math.valid;
}
}

bool processNetwork32(const NetworkModel& model,NetworkInputs32 input,
                      Block32& output,NetworkState& state) noexcept {
    if(!environment()||!finiteModel(model)||!finiteRange(input.X)||!finiteRange(input.D)||!finiteRange(input.Z))return false;
    for(const auto* bank:{&state.A,&state.B})for(const auto& a:*bank)if(!finiteRange(a))return false;
    NetworkState staged=state;Block32 rendered;Math math;
    for(unsigned t=0;t<32;++t){
        for(unsigned layer=0;layer<2;++layer){
            std::array<V,6> I,R;
            for(unsigned g=0;g<4;++g){I[g]=constant(0);R[g]=load(model.bias[layer][g]);}
            I[4]=load(model.bias[layer][4]);I[5]=load(model.bias[layer][5]);
            R[4]=load(model.bias[layer][6]);R[5]=load(model.bias[layer][7]);
            const Float4 oldA=staged.A[layer],oldB=staged.B[layer];
            if(layer==0){
                for(unsigned g=0;g<6;++g){
                    const V w=load(model.firstInput[0][g]),x=broadcast(input.X[t]);
                    I[g]=g<4?math.mul(w,x):math.fma(w,x,I[g]);
                    I[g]=math.fma(load(model.firstInput[1][g]),broadcast(g%2==0?input.D[t]:input.Z[t]),I[g]);
                }
            }else{
                const Float4 projected=words(dot4(math,model.betweenStages,staged.B[0]));
                for(unsigned g=0;g<6;++g){
                    const V w=load(model.secondInput[0][g]),x=broadcast(projected[0]);
                    I[g]=g<3?math.mul(w,x):math.fma(w,x,I[g]);
                    for(unsigned k=1;k<4;++k)I[g]=math.fma(load(model.secondInput[k][g]),broadcast(projected[k]),I[g]);
                }
            }
            const auto& recurrent=layer==0?model.firstRecurrent:model.secondRecurrent;
            for(unsigned k=0;k<4;++k)for(unsigned g=0;g<6;++g)
                R[g]=math.fma(load(recurrent[k][g]),broadcast(g%2==0?oldA[k]:oldB[k]),R[g]);
            std::array<V,4> gates;
            for(unsigned g=0;g<4;++g)if(!activation(math,math.add(R[g],I[g]),true,gates[g]))return false;
            V candA;if(!activation(math,math.fma(R[4],gates[0],I[4]),false,candA))return false;
            V keep=math.mls(load(oldA),load(oldA),gates[2]);
            staged.A[layer]=words(math.fma(candA,gates[2],keep));
            const V aux=dot4(math,model.auxiliary[layer],staged.A[layer]);
            R[5]=math.fma(load(oldB),aux,R[5]);
            V candB;if(!activation(math,math.fma(R[5],gates[1],I[5]),false,candB))return false;
            keep=math.mls(load(oldB),load(oldB),gates[3]);
            staged.B[layer]=words(math.fma(candB,gates[3],keep));
            if(!math.valid)return false;
        }
        rendered[t]=math.sumAdjacent(math.mul(load(staged.B[1]),load(model.finalProjection)));
        if(!math.valid)return false;
    }
    output=rendered;state=staged;
    return true;
}
}
