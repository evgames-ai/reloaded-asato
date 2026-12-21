#include "RecoveredMacTransposeProcessing.hpp"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error This proposed transpose processing leaf requires Apple ARM64.
#endif

namespace reloaded::dsp::transpose::mac {
namespace {
float literal(std::uint32_t u) noexcept {float x;std::memcpy(&x,&u,4);return x;}
float add(float a,float b) noexcept {float x;asm volatile("fadd %s0, %s1, %s2":"=w"(x):"w"(a),"w"(b));return x;}
float sub(float a,float b) noexcept {float x;asm volatile("fsub %s0, %s1, %s2":"=w"(x):"w"(a),"w"(b));return x;}
float mul(float a,float b) noexcept {float x;asm volatile("fmul %s0, %s1, %s2":"=w"(x):"w"(a),"w"(b));return x;}
float divide(float a,float b) noexcept {float x;asm volatile("fdiv %s0, %s1, %s2":"=w"(x):"w"(a),"w"(b));return x;}
float fused(float a,float b,float c) noexcept {float x;asm volatile("fmadd %s0, %s1, %s2, %s3":"=w"(x):"w"(a),"w"(b),"w"(c));return x;}
// ARM FMSUB c-a*b and FNMSUB a*b-c; each is one fused operation.
float subProduct(float a,float b,float c) noexcept {float x;asm volatile("fmsub %s0, %s1, %s2, %s3":"=w"(x):"w"(a),"w"(b),"w"(c));return x;}
float productSub(float a,float b,float c) noexcept {float x;asm volatile("fnmsub %s0, %s1, %s2, %s3":"=w"(x):"w"(a),"w"(b),"w"(c));return x;}
float maxZero(float a) noexcept {float x;asm volatile("fmaxnm %s0, %s1, %s2":"=w"(x):"w"(a),"w"(0.f));return x;}
float floorFloat(float a) noexcept {float x;asm volatile("frintm %s0, %s1":"=w"(x):"w"(a));return x;}
bool finite(float x) noexcept {return std::isfinite(x);}
bool fraction(float x) noexcept {return finite(x)&&x>=0.f&&x<=1.f;}
std::uint64_t currentFpcr() noexcept {std::uint64_t x;asm volatile("mrs %0, fpcr":"=r"(x)::"memory");return x;}
struct Span {std::uintptr_t first=0,last=0;bool valid=false;};
Span span(const void* p,std::size_t n) noexcept {
    const auto first=reinterpret_cast<std::uintptr_t>(p);
    if(!p||n>std::numeric_limits<std::uintptr_t>::max()-first)return {};
    return {first,first+n,true};
}
bool separate(Span a,Span b) noexcept {return a.valid&&b.valid&&(a.last<=b.first||b.last<=a.first);}
bool initialDomain(float* audio,const TransposeKernelState& s,const CosineProvider& p) noexcept {
    const auto a=span(audio,128),owner=span(&s,sizeof s),provider=span(&p,sizeof p);
    if(!supportsCurrentFpEnvironment()||!p.evaluate||!a.valid||(a.first&3u)
       ||!separate(a,owner)||!separate(provider,owner)||!separate(provider,a)
       ||s.reader.ring!=s.ring.data()||s.reader.ringSize!=8192||s.writeIndex>=8192
       ||s.reader.readIndex>=8192||!fraction(s.reader.readFraction)
       ||s.reader.speedInteger>8191||!fraction(s.reader.speedFraction)
       ||(s.detector.incomingCount!=0&&s.detector.incomingCount!=4)
       ||s.detector.signWord>255||s.detector.selectedLag<1||s.detector.selectedLag>287
       ||s.detector.periodSamples<1||s.detector.periodSamples>2400
       ||!fraction(s.detector.periodFraction)||!finite(s.blend))return false;
    for(unsigned i=0;i<32;++i)if(!finite(audio[i]))return false;
    for(const auto& b:s.filters.stages)
        if(!finite(b.b0)||!finite(b.b1)||!finite(b.b2)||!finite(b.a1)||!finite(b.a2)
           ||!finite(b.z1)||!finite(b.z2))return false;
    if(s.detector.incomingCount==4)
        for(unsigned i=0;i<4;++i)if(!finite(s.detector.incoming[i]))return false;
    // Provider-owned context must be disjoint by the caller's typed lifetime
    // contract. Its unknown extent is never guessed/read from this void pointer.
    return true;
}
bool filterBank(std::array<float,32>& audio,TransposeFilterBank& filters) noexcept {
    for(auto& b:filters.stages) {
        float z1=b.z1,z2=b.z2;
        for(unsigned i=0;i<32;++i) {
            const float in=audio[i],out=fused(in,b.b0,z1);
            const float t=fused(in,b.b1,z2);
            const float nextZ1=subProduct(out,b.a1,t);
            const float m=mul(out,b.a2),nextZ2=productSub(in,b.b2,m);
            if(!finite(out)||!finite(t)||!finite(nextZ1)||!finite(m)||!finite(nextZ2))return false;
            audio[i]=out;z1=nextZ1;z2=nextZ2;
        }
        b.z1=z1;b.z2=z2;
    }
    return true;
}
unsigned popcount8(unsigned x) noexcept {
    x=((x>>1)&0x55u)+(x&0x55u);x=((x>>2)&0x33u)+(x&0x33u);return (x&15u)+(x>>4);
}
std::uint32_t score(const TransposeDetector& s,unsigned i) noexcept {return static_cast<std::uint32_t>(s.differences[i]);}
void score(TransposeDetector& s,unsigned i,std::uint32_t u) noexcept {std::memcpy(&s.differences[i],&u,4);}
bool detector(TransposeDetector& s) noexcept {
    const unsigned old=s.signs[0xf0];
    for(unsigned i=0;i<109;++i)score(s,i,score(s,i)-popcount8(old^s.signs[0xfc+i]));
    for(unsigned i=0;i<180;++i)
        score(s,109+i,score(s,109+i)-popcount8(s.signs[242+2*i]^s.signs[363+3*i]));
    std::memmove(s.signs.data()+8,s.signs.data(),1016);
    std::uint32_t word=s.signWord;
    for(unsigned i=0;i<8;++i)word+=std::uint32_t(s.incoming[i]>0.f)<<(8+i);
    for(unsigned i=0;i<8;++i)s.signs[i]=std::uint8_t(word>>(8-i));
    s.signWord=word>>8;
    for(unsigned i=0;i<289;++i)score(s,i,score(s,i)+popcount8(std::uint8_t(s.signWord)^s.signs[12+i]));
    std::uint32_t bestScore=600,bestWeight=1;
    for(unsigned i=1;i<=287;++i) {
        const std::uint32_t lag=2*i+24,weight=std::max(240u,lag),middle=score(s,i);
        if(middle*bestWeight<=weight*bestScore
           &&middle*std::max(240u,lag-2)<=score(s,i-1)*weight
           &&middle*std::max(240u,lag+2)<=score(s,i+1)*weight) {
            s.selectedLag=i;bestScore=middle;bestWeight=weight;
        }
    }
    const auto i=s.selectedLag;
    const float middle=divide(float(score(s,i)),float(std::max(240u,2*i+24)));
    const float next=divide(float(score(s,i+1)),float(std::max(240u,2*i+26)));
    const float previous=divide(float(score(s,i-1)),float(std::max(240u,2*i+22)));
    const float gradient=mul(sub(next,previous),.5f);
    const float t=fused(middle,-2.f,next),sum=add(t,previous),curvature=mul(sum,.5f);
    if(!finite(middle)||!finite(next)||!finite(previous)||!finite(gradient)
       ||!finite(t)||!finite(sum)||!finite(curvature))return false;
    const float left=add(std::fabs(gradient),literal(0x358637bdu));
    const float magnitude=std::fabs(curvature),right=add(magnitude,magnitude);
    float offset=0.f;
    if(left<=right)offset=divide(-gradient,sum);
    const float shift=mul(offset,8.f);
    if(!finite(left)||!finite(right)||!finite(offset)||!finite(shift)||shift< -8.f||shift>8.f)return false;
    std::uint32_t period=8*i+96;float f=shift;
    if(shift>=1.f) {
        const float n=floorFloat(shift);period+=static_cast<std::uint32_t>(n);f=sub(shift,n);
    } else if(shift<0.f) {
        const float n=floorFloat(-shift);period-=static_cast<std::uint32_t>(n)+1;f=add(add(shift,1.f),n);
    }
    if(period<1||period>2400||!fraction(f))return false;
    s.periodSamples=period;s.periodFraction=f;
    const float first=fused(offset,curvature,gradient),second=fused(first,offset,middle);
    const float confidence=sub(1.f,second);
    if(!finite(first)||!finite(second)||!finite(confidence))return false;
    s.confidence=confidence;return true;
}
bool refreshSpeed(TransposeGrainReader& r) noexcept {
    if(!finite(r.desiredRatio)||r.desiredRatio<0.f||r.desiredRatio>8191.f)return false;
    const float n=floorFloat(maxZero(r.desiredRatio));
    r.speedInteger=static_cast<std::uint32_t>(n);r.speedFraction=sub(r.desiredRatio,n);
    return fraction(r.speedFraction);
}
bool interpolate(const TransposeGrainReader& r,std::uint32_t i,float f,float& out) noexcept {
    const float a=r.ring[i],b=r.ring[(i+1)&8191];
    if(!finite(a)||!finite(b)||!fraction(f))return false;
    const float difference=sub(b,a);out=fused(difference,f,a);
    return finite(difference)&&finite(out);
}
bool grain(TransposeGrainReader& r,std::uint32_t& readIndex,std::uint32_t writeIndex,
           std::uint32_t period,float periodFraction,const CosineProvider& cosine,float& out) noexcept {
    const std::uint32_t distance=(readIndex>=writeIndex?readIndex:8192+readIndex)-writeIndex;
    const float speed=add(float(r.speedInteger),r.speedFraction);
    if(!finite(speed))return false;
    std::uint32_t threshold=0;bool forwardArmed=false;
    if(speed>1.f) {
        const float t=maxZero(fused(speed,128.f,literal(0xc2e66666u)));
        if(!finite(t)||t>1048576.f)return false;
        threshold=static_cast<std::uint32_t>(floorFloat(t));
        if(distance<threshold&&r.remaining==0) {
            const float denominator=add(speed,literal(0xbf666666u));
            const float quotient=maxZero(divide(float(distance),denominator)),length=floorFloat(quotient);
            if(!finite(denominator)||denominator<=0.f||!finite(quotient)||length<0.f||length>81920.f)return false;
            r.remaining=static_cast<std::uint32_t>(length);r.inverseLength=divide(1.f,length);
            r.capturedPeriod=period;r.capturedFraction=periodFraction;r.backwards=0;forwardArmed=true;
            // length0 deliberately retains +Inf while inactive; no cosine or
            // use of this inverse occurs in that branch.
        }
    }
    if(!forwardArmed&&distance>period+2*threshold&&r.remaining==0) {
        r.remaining=128;r.inverseLength=literal(0x3c000000u);
        r.capturedPeriod=period;r.capturedFraction=periodFraction;r.backwards=1;
    }
    std::uint32_t selectedIndex=readIndex;float selectedFraction=r.readFraction;
    if(r.remaining==0) {
        if(!refreshSpeed(r)||!interpolate(r,readIndex,r.readFraction,out))return false;
    } else {
        if(r.capturedPeriod<1||r.capturedPeriod>2400||!fraction(r.capturedFraction)
           ||!finite(r.inverseLength)||r.inverseLength<0.f)return false;
        std::uint32_t other;float otherFraction;
        if(r.backwards==0) {
            other=readIndex+r.capturedPeriod;otherFraction=add(r.capturedFraction,r.readFraction);
            if(otherFraction>1.f){otherFraction=add(otherFraction,-1.f);++other;}
        } else {
            other=readIndex-r.capturedPeriod;otherFraction=sub(r.readFraction,r.capturedFraction);
            if(otherFraction<0.f){otherFraction=add(otherFraction,1.f);--other;}
        }
        other&=8191;
        float current,alternate;
        if(!interpolate(r,readIndex,r.readFraction,current)||!interpolate(r,other,otherFraction,alternate))return false;
        const float angularStep=mul(literal(0x40490fdbu),r.inverseLength);
        const float angle=mul(float(r.remaining),angularStep);
        if(!finite(angularStep)||!finite(angle))return false;
        float c;
        if(!cosine.evaluate(cosine.context,angle,c)||!finite(c))return false;
        const float otherWeight=fused(c,.5f,.5f),currentWeight=subProduct(c,.5f,.5f);
        const float otherPart=mul(otherWeight,alternate);out=fused(currentWeight,current,otherPart);
        if(!finite(otherWeight)||!finite(currentWeight)||!finite(otherPart)||!finite(out))return false;
        --r.remaining;
        if(r.remaining==0) {
            selectedIndex=other;selectedFraction=otherFraction;
            if(!refreshSpeed(r))return false;
        }
    }
    const float next=sub(selectedFraction,r.speedFraction);
    readIndex=(selectedIndex-r.speedInteger-std::uint32_t(next<0.f))&8191;
    r.readFraction=next<0.f?add(next,1.f):next;
    return fraction(r.readFraction)&&finite(out);
}
} // namespace

bool supportsCurrentFpEnvironment() noexcept {const auto x=currentFpcr();return x==0||x==(std::uint64_t{1}<<24);}
bool processMacTransposeKernelBlock32(float* samples,TransposeKernelState& s,const CosineProvider& provider) noexcept {
    if(!initialDomain(samples,s,provider))return false;
    const auto chosen=provider;
    std::memcpy(s.original.data(),samples,128);std::memcpy(s.filtered.data(),samples,128);
    if(!filterBank(s.filtered,s.filters))return false;
    const unsigned count=s.detector.incomingCount;
    for(unsigned i=0;i<4;++i){s.decimated[i]=s.filtered[i*8];s.detector.incoming[count+i]=s.decimated[i];}
    s.detector.incomingCount=(count+4)&7;
    if(s.detector.incomingCount==0&&!detector(s.detector))return false;
    s.periodCache=s.processingPeriod=s.detector.periodSamples;
    s.fractionCache=s.processingFraction=s.detector.periodFraction;
    auto readIndex=s.reader.readIndex,writeIndex=s.writeIndex;
    for(unsigned i=0;i<32;++i) {
        s.ring[writeIndex]=samples[i];float out;
        if(!grain(s.reader,readIndex,writeIndex,s.processingPeriod,s.processingFraction,chosen,out))return false;
        samples[i]=out;writeIndex=(writeIndex-1)&8191;
    }
    s.reader.readIndex=readIndex;s.writeIndex=writeIndex;
    for(unsigned i=0;i<32;++i) {
        const float difference=sub(samples[i],s.original[i]),out=fused(difference,s.blend,s.original[i]);
        if(!finite(difference)||!finite(out))return false;
        samples[i]=out;
    }
    return true;
}
} // namespace reloaded::dsp::transpose::mac
