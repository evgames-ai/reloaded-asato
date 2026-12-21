#include "RecoveredTapeSaturationNetwork.hpp"
#include "../../amps/RecoveredAmpNetwork.hpp"
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
#include "RecoveredTapeSaturationWeights.inc"
#include "RecoveredTapeSaturationLiterals.inc"
using V=std::array<float,8>;
V load(const float* p) noexcept {V x;std::copy_n(p,8,x.begin());return x;}
void store(float* p,const V& x) noexcept {std::copy(x.begin(),x.end(),p);}
V mul(const V& a,const V& b) noexcept {V x;for(unsigned j=0;j<8;++j)x[j]=a[j]*b[j];return x;}
V add(const V& a,const V& b) noexcept {V x;for(unsigned j=0;j<8;++j)x[j]=a[j]+b[j];return x;}
V broadcast(float x) noexcept {V v;v.fill(x);return v;}
V tanh8(const V& a) noexcept {V x;for(unsigned j=0;j<8;++j)x[j]=amps::networkTanh(a[j]);return x;}
V sigmoid(const V& a) noexcept {V x;for(unsigned j=0;j<8;++j){const float t=amps::networkTanh(a[j]*.5f);x[j]=t*.5f+.5f;}return x;}
V nextState(const V& old,const V& candidate,const V& update) noexcept {
    V x;for(unsigned j=0;j<8;++j){const float keep=1.0f-update[j];const float a=keep*old[j];const float b=candidate[j]*update[j];x[j]=a+b;}return x;
}
}

void conditionTapeSaturationNetwork(TapeSaturationArena& a,float drive,
    float& previous,float& dcTarget,float& dcCurrent) noexcept {
    std::array<float,16> v;
    if(drive>=C145ce01bc) {
        const float t=(drive-C145ce01bc)*C145cdf95c,u=1.0f-t;
        v[0]=u*C145cdfae4+t*C145cdfb80;
        v[1]=u*C145ce0610-t*C145cdfb00;
        v[2]=t*C145cdfb60+u*C145cdfadc;
        v[3]=t*C145cdfb04-u*C145cdf970;
        v[4]=u*C145ce0604-t*C145cdfb90;
        v[5]=t*C145ce05ac-u*C145cdf890;
        v[6]=t*C145cdf7fc-u*C145cdf840;
        v[7]=t*C145ce05a0-u*C145cdf87c;
        v[8]=u*C145ce05b4-t*C145cdf910;
        v[9]=u*C145ce0628-t*C145cdfb8c;
        v[10]=t*C145cdf9c0+u*C145cdfa0c;
        v[11]=u*C145cdfb3c+t*C145cdfb50;
        v[12]=u*C145cdf960+t*C145cdf980;
        v[13]=u*C145cdf8c0+t*C145cdf8e0;
        v[14]=t*C145ce058c-u*C145cdf848;
        v[15]=t*C145ce05c8-u*C145cdf938;
    }else{
        const float t=drive*C145cdf95c,u=1.0f-t;
        v[0]=t*C145cdfae4-u*C145cdf9dc;
        v[1]=t*C145ce0610-u*C145cdfb1c;
        v[2]=u*C145cdfaa8+t*C145cdfadc;
        v[3]=t*C145ce05dc-u*C145cdfb34;
        v[4]=u*C145ce05d8-t*C145cdfa78;
        v[5]=u*C145ce05b0-t*C145cdf890;
        v[6]=t*C145ce0590-u*C145cdf868;
        v[7]=t*C145ce05a4-u*C145cdf888;
        v[8]=t*C145ce05b4-u*C145cdf884;
        v[9]=u*C145ce0624-t*C145cdfb84;
        v[10]=u*C145cdfa30+t*C145cdfa0c;
        v[11]=t*C145cdfb3c+u*C145cdfb28;
        v[12]=t*C145cdf960+u*C145cdf948;
        v[13]=t*C145cdf8c0+u*C145cdf8a0;
        v[14]=t*C145ce0598-u*C145cdf84c;
        v[15]=u*C145ce05c4-t*C145cdf938;
    }
    std::fill_n(a.values.data()+0x750/4,32,0.0f);
    for(unsigned layer=0;layer<2;++layer)
        for(unsigned j=0;j<4;++j){
            a.values[0x790/4+layer*8+j]=v[layer*8+j];
            a.values[0x750/4+layer*8+j]=v[layer*8+4+j];
        }
    previous=drive;
    const float scaled=drive*C145cdf8d0;
    dcTarget=scaled>.5f?C145ce059c-((scaled-.5f)*C145cdffc8)*C145cdf804
                        :C145ce0594-(scaled*C145cdffc8)*C145cdf7f4;
    dcCurrent=dcTarget;
}

void loadRecoveredTapeSaturationWeights(TapeSaturationArena& a) noexcept {
    for(const auto& x:recoveredTapeWeightWords)std::memcpy(a.values.data()+x.index,&x.bits,4);
    std::fill_n(a.values.data()+0x750/4,32,0.0f);
}

void processTapeSaturationNetworkBlock32(const float* input,const float* zero,
    const float* drive,float* output,TapeSaturationArena& arena) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    auto* base=arena.values.data();
    const float* wi=base;const float* wr=base+0xc0/4;
    const float* whi=base+0x240/4;const float* whr=base+0x3c0/4;
    const float* projection=base+0x540/4;const float* auxiliary=base+0x5b0/4;
    const float* biases=base+0x650/4;
    float* b=base+0x750/4;float* a=base+0x790/4;float* s=base+0x7d0/4;
    for(unsigned sample=0;sample<32;++sample) {
        const float features[2][2]{{input[sample],input[sample]},{drive[sample],zero[sample]}};
        for(unsigned layer=0;layer<2;++layer) {
            std::fill_n(s,16,0.0f);
            std::copy_n(biases+layer*32,16,s+24);
            std::copy_n(biases+layer*32+16,8,s+16);
            std::copy_n(biases+layer*32+24,8,s+40);
            std::fill_n(s+48,28,0.0f);
            if(layer==0) {
                for(unsigned k=0;k<2;++k) {
                    store(s+52,broadcast(features[k][0]));
                    store(s+56,broadcast(features[k][1]));
                    const V feature=load(s+52);
                    for(unsigned gate=0;gate<24;gate+=8)
                        store(s+gate,add(mul(load(wi+k*24+gate),feature),load(s+gate)));
                }
            } else {
                for(unsigned k=0;k<4;++k)
                    store(s+64,add(load(s+64),mul(load(projection+k*4),broadcast(b[k]))));
            }
            for(unsigned k=0;k<4;++k) {
                store(s+52,broadcast(a[layer*8+k]));
                store(s+56,broadcast(b[layer*8+k]));
                const V recurrent=load(s+52);
                for(unsigned gate=0;gate<24;gate+=8) {
                    if(layer!=0)store(s+gate,add(load(s+gate),mul(load(whi+k*24+gate),broadcast(s[64+k]))));
                    const float* w=layer==0?wr:whr;
                    store(s+24+gate,add(load(s+24+gate),mul(load(w+k*24+gate),recurrent)));
                }
            }
            for(unsigned gate=0;gate<16;gate+=8)
                store(s+76+gate,sigmoid(add(load(s+gate),load(s+24+gate))));
            const V candidateA=tanh8(add(mul(load(s+76),load(s+40)),load(s+16)));
            store(a+layer*8,nextState(load(a+layer*8),candidateA,load(s+84)));
            std::fill_n(s+52,12,0.0f);
            for(unsigned k=0;k<4;++k)
                store(s+52,add(load(s+52),mul(load(auxiliary+layer*20+k*4),broadcast(a[layer*8+k]))));
            store(s+44,add(load(s+44),mul(load(s+52),load(b+layer*8))));
            const V candidateB=tanh8(add(mul(load(s+80),load(s+44)),load(s+20)));
            store(b+layer*8,nextState(load(b+layer*8),candidateB,load(s+88)));
        }
        const V products=mul(load(projection+20),load(b+8));
        const float a0=products[0]+products[4],a1=products[1]+products[5];
        const float a2=products[2]+products[6],a3=products[3]+products[7];
        output[sample]=(a0+a1)+(a2+a3);
    }
}
} // namespace reloaded::dsp::timefx::tape
