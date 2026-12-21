#include "RecoveredTransposePrimitives.hpp"
#include "../RecoveredFilterMath.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
namespace reloaded::dsp::transpose {
namespace {
unsigned popcount8(unsigned bits)noexcept{
    bits=((bits>>1)&0x55)+(bits&0x55);bits=((bits>>2)&0x33)+(bits&0x33);return(bits&15)+(bits>>4);
}
void updateGrainSpeed(TransposeGrainReader& s)noexcept{
    s.speedInteger=std::uint32_t(std::floor(std::max(0.f,s.desiredRatio)));
    s.speedFraction=s.desiredRatio-float(s.speedInteger);
}
}
void prepareTransposeFilterBank(TransposeFilterBank& s)noexcept{
    for(auto& stage:s.stages)stage=TransposeFilterStage{};
    for(unsigned i=0;i<4;++i){const float angle=float(i)*2.f*.19634955f+1.5707964f+.19634955f;
        s.roots[i]=crtFilterCos(angle)*2.f;}
    for(unsigned i=0;i<4;++i){auto& b=s.stages[i];const float c=s.roots[i];
        const float inverse=1.f/((103.08685f-c*10.15317f)+1.f);
        b.b0=inverse;b.b1=inverse*2.f;b.b2=inverse;b.a1=inverse*-204.1737f;
        b.a2=(c*10.15317f+103.08685f+1.f)*inverse;
    }
}
void processTransposeFilterBank32(float* samples,TransposeFilterBank& s)noexcept{
    // Read the register sequence, rather than Ghidra's reassociated expanded
    // sample formula: each z1 addition finishes before the next b0 product.
    for(auto& b:s.stages)for(unsigned i=0;i<32;++i){const float input=samples[i];
        const float output=input*b.b0+b.z1;
        b.z1=(input*b.b1-output*b.a1)+b.z2;
        b.z2=input*b.b2-output*b.a2;samples[i]=output;
    }
}
void processTransposeDetector(TransposeDetector& s)noexcept{
    const auto previous=s.signs[0xf0];
    for(unsigned i=0;i<109;++i)s.differences[i]-=int(popcount8(previous^s.signs[0xfc+i]));
    for(unsigned i=121;i<301;++i)s.differences[109+i-121]-=int(popcount8(s.signs[i*3]^s.signs[i*2]));
    std::memmove(s.signs.data()+8,s.signs.data(),1016);
    for(unsigned i=0;i<8;++i)s.signWord+=std::uint32_t(s.incoming[i]>0.f)<<(8+i);
    for(unsigned i=0;i<8;++i)s.signs[7-i]=std::uint8_t(s.signWord>>(i+1));
    s.signWord>>=8;
    for(unsigned i=0;i<289;++i)s.differences[i]+=int(popcount8(std::uint8_t(s.signWord)^s.signs[12+i]));
    std::uint32_t bestScore=600,bestWeight=1;
    for(unsigned i=1,lag=26;lag<600;++i,lag+=2){
        const auto middle=std::uint32_t(s.differences[i]);const unsigned weight=std::max(240u,lag);
        if(middle*std::max(240u,lag+2)<=weight*std::uint32_t(s.differences[i+1])
            &&middle*bestWeight<=weight*bestScore
            &&middle*std::max(240u,lag-2)<=weight*std::uint32_t(s.differences[i-1])){
            s.selectedLag=i;bestWeight=weight;bestScore=middle;
        }
    }
    const auto selected=s.selectedLag;const unsigned middleLag=(selected+12)*2;
    const float previousScore=float(std::uint32_t(s.differences[selected-1]))/float(std::max(240u,selected*2+22));
    const float score=float(std::uint32_t(s.differences[selected]))/float(std::max(240u,middleLag));
    const float nextScore=float(std::uint32_t(s.differences[selected+1]))/float(std::max(240u,selected*2+26));
    const float gradient=(nextScore-previousScore)*.5f;
    const float curvature=((nextScore-score*2.f)+previousScore)*.5f;
    float offset=0.f;
    if(std::fabs(gradient)+1.e-6f<=std::fabs(curvature)*2.f)offset=gradient/(curvature*-2.f);
    const float shift=offset*8.f;s.periodSamples=(selected+12)*8;s.periodFraction=shift;
    if(shift>=1.f){const float whole=std::floor(shift);s.periodSamples+=std::uint32_t(whole);s.periodFraction=shift-whole;}
    else if(shift<0.f){const float whole=std::floor(-shift);s.periodSamples=s.periodSamples-std::uint32_t(whole)-1;s.periodFraction=(whole+1.f)+shift;}
    s.confidence=1.f-((offset*curvature+gradient)*offset+score);
}
float readTransposeGrain(TransposeGrainReader& s,std::uint32_t writeIndex,std::uint32_t period,float fraction)noexcept{
    const unsigned distance=s.readIndex>=writeIndex?s.readIndex-writeIndex:s.ringSize-writeIndex+s.readIndex;
    unsigned threshold=0;const float speed=float(s.speedInteger)+s.speedFraction;
    if(speed>1.f){
        threshold=unsigned(std::floor(std::max(0.f,(speed-.9f)*128.f)));
        if(distance<threshold&&s.remaining==0){
            s.remaining=unsigned(std::floor(std::max(0.f,float(distance)/(speed-.9f))));
            s.inverseLength=1.f/float(s.remaining);s.capturedPeriod=period;s.capturedFraction=fraction;s.backwards=0;
            goto ready;
        }
    }
    if(distance>period+threshold*2&&s.remaining==0){
        s.remaining=128;s.inverseLength=.0078125f;s.capturedPeriod=period;s.capturedFraction=fraction;s.backwards=1;
    }
ready:
    float output;
    if(s.remaining==0){
        updateGrainSpeed(s);
        output=s.readFraction*s.ring[(s.readIndex+1)&(s.ringSize-1)]+(1.f-s.readFraction)*s.ring[s.readIndex];
    }else{
        unsigned other;float otherFraction;
        if(s.backwards==0){other=s.readIndex+s.capturedPeriod;otherFraction=s.readFraction+s.capturedFraction;
            if(otherFraction>1.f){otherFraction=otherFraction-1.f;++other;}}
        else{other=s.readIndex-s.capturedPeriod;otherFraction=s.readFraction-s.capturedFraction;
            if(otherFraction<0.f){--other;otherFraction=otherFraction+1.f;}}
        other&=s.ringSize-1;
        const float window=(crtFilterCos(float(s.remaining)*s.inverseLength*0x1.921fb6p+1f)+1.f)*.5f;
        const float a=(1.f-s.readFraction)*s.ring[s.readIndex]+s.readFraction*s.ring[(s.readIndex+1)&(s.ringSize-1)];
        const float b=(1.f-otherFraction)*s.ring[other]+otherFraction*s.ring[(other+1)&(s.ringSize-1)];
        output=a*(1.f-window)+b*window;
        if(--s.remaining==0){s.readIndex=other;s.readFraction=otherFraction;updateGrainSpeed(s);}
    }
    const float next=s.readFraction-s.speedFraction;s.readIndex-=s.speedInteger;s.readFraction=next;
    if(next<0.f){--s.readIndex;s.readFraction=next+1.f;}s.readIndex&=s.ringSize-1;return output;
}
} // namespace reloaded::dsp::transpose
