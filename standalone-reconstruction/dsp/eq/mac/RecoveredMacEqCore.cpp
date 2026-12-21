#include "RecoveredMacEqCore.hpp"
#include <cmath>
#include <cstring>
#include <math.h>

namespace reloaded::dsp::eq::mac {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
namespace {
float bits(std::uint32_t v) noexcept {float x;std::memcpy(&x,&v,4);return x;}
float madd(float a,float b,float c) noexcept {return ::fmaf(a,b,c);}
// ARM FMSUB = c-a*b, FNMSUB = a*b-c. See OwnedFmaSemantics.asm.
float msub(float a,float b,float c) noexcept {return ::fmaf(-a,b,c);}
float nmsub(float a,float b,float c) noexcept {return ::fmaf(a,b,-c);}
float advance(GainState& g) noexcept {
    if(std::fabs(g.target-g.current)>1.e-5f&&g.remainingSamples>0.f) {
        g.current=g.current+(g.target-g.current)/g.remainingSamples;
        g.remainingSamples=std::fmax(g.remainingSamples-1.f,0.f);
    }
    return g.current;
}
void stereoGain(float* l,float* r,GainState& g) noexcept {
    if(std::fabs(g.target-g.current)>1.e-5f&&g.remainingSamples>0.f) {
        const float delta=((g.target-g.current)*32.f)/g.remainingSamples;
        const float next=g.current+delta;
        float value=g.current;
        std::array<float,32> ramp;
        ramp[0]=value;
        for(unsigned i=1;i<32;++i)ramp[i]=value=madd(delta,.03125f,value);
        for(unsigned i=0;i<32;++i){l[i]=l[i]*ramp[i];r[i]=r[i]*ramp[i];}
        g.remainingSamples=std::fmax(g.remainingSamples-32.f,0.f);g.current=next;
    } else {
        g.current=g.target;g.remainingSamples=0.f;
        for(unsigned i=0;i<32;++i){l[i]=l[i]*g.current;r[i]=r[i]*g.current;}
    }
}
void snapReset(GainState& g,float desired) noexcept {
    if(std::fabs(g.target-desired)>1.e-5f)g.target=desired;
    g.current=g.target;g.remainingSamples=0.f;
}
}

EqBiquadCoefficients coefficients(RecoveredFilterType type,float frequency,float q,float gain) noexcept {
    EqBiquadCoefficients c;
    const auto kind=static_cast<std::uint32_t>(type);
    if(kind>=9)return c;
    if(kind==4) {
        const float root=std::sqrt(std::fmax(gain,bits(0x322bcc77)));
        const auto sc=::__sincosf_stret(frequency*bits(0x3909421f));
        const float alpha=sc.__sinval/(q+q),cosine=sc.__cosval*-2.f;
        const float numerator=alpha*root,denominator=alpha/root;
        const float norm=1.f/(denominator+1.f);
        c.b0=madd(numerator,norm,norm);c.b1=cosine*norm;
        c.b2=msub(numerator,norm,norm);c.a1=c.b1;
        c.a2=msub(denominator,norm,norm);return c;
    }
    if(kind==6||kind==8) {
        const float root=std::fmax(std::sqrt(gain),0.f);
        const float minus=root-1.f,plus=root+1.f;
        const auto sc=::__sincosf_stret(std::fmax(frequency,2.f)*bits(0x3909421f));
        const float alpha=(std::sqrt(root)*sc.__sinval)/q;
        if(kind==6) {
            const float third=madd(minus,sc.__cosval,plus);
            const float norm=1.f/(third+alpha);
            const float first=msub(minus,sc.__cosval,plus);
            const float b0=first+alpha,b2=first-alpha;
            const float b1=msub(plus,sc.__cosval,minus);
            const float a1=madd(plus,sc.__cosval,minus)*-2.f;
            const float a2=third-alpha,scale=norm*root;
            c.b0=scale*b0;c.b1=scale*(b1+b1);c.b2=scale*b2;
            c.a1=a1*norm;c.a2=norm*a2;
        } else {
            const float first=msub(minus,sc.__cosval,plus);
            const float norm=1.f/(first+alpha);
            const float third=madd(minus,sc.__cosval,plus);
            const float b0=third+alpha,b2=third-alpha;
            const float b1=madd(plus,sc.__cosval,minus);
            const float a1=msub(plus,sc.__cosval,minus);
            const float a2=first-alpha,scale=norm*root;
            c.b0=scale*b0;c.b1=scale*(-2.f*b1);c.b2=scale*b2;
            c.a1=(norm+norm)*a1;c.a2=norm*a2;
        }
        return c;
    }
    float tangent=::tanf(frequency*bits(0x3889421f));
    if(kind==0||kind==2) {
        const float norm=1.f/(tangent+1.f);
        c.b0=kind==0?norm*tangent:norm;c.b1=kind==0?c.b0:-norm;
        c.b2=c.a2=0.f;c.a1=nmsub(tangent,norm,norm);return c;
    }
    if(kind==1||kind==3) {
        if(kind==1)tangent=1.f/tangent;
        const float squared=tangent*tangent,damping=tangent/q;
        const float norm=1.f/madd(tangent,tangent,damping+1.f);
        c.b0=c.b2=norm;c.b1=kind==1?norm+norm:norm*-2.f;
        c.a1=kind==1?msub(squared,norm+norm,norm+norm):madd(squared,2.f,-2.f)*norm;
        c.a2=madd(tangent,tangent,1.f-damping)*norm;return c;
    }
    const float root=std::sqrt(gain);
    if(kind==5) {
        const float norm=1.f/(tangent+root);
        c.b0=madd(tangent,gain,root)*norm;c.b1=nmsub(tangent,gain,root)*norm;
        c.a1=(tangent-root)*norm;
    } else { // kind 7
        const float product=tangent*root;
        const float norm=1.f/madd(tangent,root,1.f);
        c.b0=norm*madd(tangent,root,gain);c.b1=norm*nmsub(tangent,root,gain);
        c.a1=nmsub(product,norm,norm);
    }
    c.b2=c.a2=0.f;return c;
}

EqBiquadCoefficients updateBand(DynamicBand& b,bool force) noexcept {
    bool f=false,q=false,g=false;
    if(!force) {
        f=std::fabs(b.frequency-b.currentFrequency)>.01f;
        q=std::fabs(b.q-b.currentQ)>bits(0x3a83126f);
        g=std::fabs(b.linearGain-b.currentGain)>bits(0x38d1b717);
    }
    b.changedFlags=(b.changedFlags&0xff000000u)|unsigned(f)|(unsigned(q)<<8)|(unsigned(g)<<16);
    b.currentFrequency=f?madd(b.frequency-b.currentFrequency,b.smoothing,b.currentFrequency):b.frequency;
    b.currentQ=q?madd(b.q-b.currentQ,b.smoothing,b.currentQ):b.q;
    b.currentGain=g?madd(b.linearGain-b.currentGain,b.smoothing,b.currentGain):b.linearGain;
    return coefficients(b.type,b.currentFrequency,b.currentQ,b.currentGain);
}

void processChunk4(float* l,float* r,EqCascade11State& s) noexcept {
    float* channels[]{l,r};
    for(unsigned channel=0;channel<2;++channel)for(unsigned i=0;i<11;++i) {
        const auto& c=s.coefficients[i];auto& z=s.channels[channel][i];
        float z1=z.z1,z2=z.z2;
        for(unsigned frame=0;frame<4;++frame) {
            const float input=channels[channel][frame];
            const float wet=advance(z.wet),dry=advance(z.dry);
            const float filtered=madd(input,c.b0,z1);
            const float first=madd(input,c.b1,z2);
            z1=msub(filtered,c.a1,first);
            const float second=filtered*c.a2;
            z2=nmsub(input,c.b2,second);
            const float wetOutput=wet*filtered;
            channels[channel][frame]=madd(dry,input,wetOutput);
        }
        z.z1=z1;z.z2=z2;
    }
}
void processDynamicBlock32(float* l,float* r,DynamicEqState& s) noexcept {
    for(unsigned offset=0;offset<32;offset+=4) {
        for(unsigned i=0;i<11;++i)s.cascade.coefficients[i]=updateBand(s.bands[i],false);
        processChunk4(l+offset,r+offset,s.cascade);
    }
}
void prepareNumericInner(DynamicEqState& s,const std::array<std::uint8_t,11>& flags) noexcept {
    for(unsigned i=0;i<11;++i)s.cascade.coefficients[i]=updateBand(s.bands[i],true);
    for(unsigned channel=0;channel<2;++channel)for(unsigned i=0;i<11;++i) {
        auto& z=s.cascade.channels[channel][i];z.z1=z.z2=0.f;
        snapReset(z.wet,flags[i]?0.f:1.f);snapReset(z.dry,flags[i]?1.f:0.f);
    }
}
void processStereoGainBlock32(float* l,float* r,GainState& s) noexcept {stereoGain(l,r,s);}
} // namespace reloaded::dsp::eq::mac
