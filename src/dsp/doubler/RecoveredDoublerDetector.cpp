#include "RecoveredDoublerPrimitives.hpp"
#include "../RecoveredFilterMath.hpp"
#include <algorithm>
#include <cstring>

namespace reloaded::dsp::doubler {
namespace {
float fromBits(std::uint32_t u) noexcept {float f;std::memcpy(&f,&u,4);return f;}
void split(DoublerAllpassState& s,float* low,float* high,unsigned n) noexcept {
    for(unsigned i=0;i<n;++i){
        const float x=low[i];
        const float a=s.third*0.6666667f+s.first*0.33333334f;
        const float v=(x-s.second)*0.33333334f;
        const float b=v+s.second;
        s.second=s.third;s.first=b;s.third=v+x;
        low[i]=(b+a)*0.5f;high[i]=(b-a)*0.5f;
    }
}
float energy(DoublerBandEnergyState& s,const float* x,unsigned n,bool cascade=true) noexcept {
    float a=0,b=0;
    for(unsigned i=0;i<n;++i){
        const float power=x[i]*x[i];
        float v=s.first*s.a1First+power;
        a=(s.first+v)*s.b0First;s.first=v;
        v=s.second*s.a1Second+(cascade?a:power);
        b=(s.second+v)*s.b0Second;s.second=v;
    }
    return (a-b)/std::max(a+b,fromBits(0x2b8cbccc));
}
void decimate(float* x,unsigned n) noexcept {for(unsigned i=0;i<n;++i)x[i]=x[i*2];}
}
void resetDoublerDetector(DoublerDetectorState& s) noexcept {
    for(auto& p:s.splitters){p.first=0;p.second=0;p.third=0;p.flags[0]=1;}
    for(auto& p:s.bands){p.first=0;p.second=0;p.flags[0]=1;}
    s.cooldown=0;s.power=0;
}
void initialiseDoublerDetector(DoublerDetectorState& s) noexcept {
    s.cooldown=0;s.threshold=fromBits(0x358637bd);s.power=0;
    s.attackCoefficient=fromBits(0x3f7ab8ca);s.releaseCoefficient=fromBits(0x3f7ff259);
    for(auto& p:s.splitters)p.flags[0]=0;
    for(auto& p:s.bands){p.flags[0]=0;p.flags[1]=0;}
    const std::array<std::uint32_t,7> firstAngles{0x3aab92a6,0x3b2b92a6,0x3bab92a6,0x3c2b92a6,0x3cab92a6,0x3d2b92a6,0x3d2b92a6};
    const std::array<std::uint32_t,7> secondAngles{0x39ab92a6,0x3a2b92a6,0x3aab92a6,0x3b2b92a6,0x3bab92a6,0x3c2b92a6,0x3c2b92a6};
    for(unsigned i=0;i<7;++i){auto& p=s.bands[i];
        const float a=1.0f/crtFilterTan(fromBits(firstAngles[i]));
        const float b=1.0f/crtFilterTan(fromBits(secondAngles[i]));
        p.b0First=1.0f/(a+1.0f);p.a1First=(a-1.0f)*p.b0First;
        p.b0Second=1.0f/(b+1.0f);p.a1Second=(b-1.0f)*p.b0Second;p.flags[1]=1;
    }
    resetDoublerDetector(s);
}
bool processDoublerDetectorBlock32(DoublerDetectorState& s,const float* input) noexcept {
    float power=s.power;
    for(unsigned i=0;i<32;++i){const float x=input[i]*input[i];
        const float c=x<=power?s.releaseCoefficient:s.attackCoefficient;
        power=(power-x)*c+x;s.power=power;
    }
    const float threshold=s.threshold;
    std::array<float,32> low,high;std::copy_n(input,32,low.data());
    split(s.splitters[0],low.data(),high.data(),32);
    const float band0=energy(s.bands[0],high.data(),32);
    decimate(low.data(),16);split(s.splitters[1],low.data(),high.data(),16);
    const float band1=energy(s.bands[1],high.data(),16);
    decimate(low.data(),8);split(s.splitters[2],low.data(),high.data(),8);
    const float band2=energy(s.bands[2],high.data(),8);
    decimate(low.data(),4);split(s.splitters[3],low.data(),high.data(),4);
    const float band3=energy(s.bands[3],high.data(),4);
    decimate(low.data(),2);split(s.splitters[4],low.data(),high.data(),2);
    const float band4=energy(s.bands[4],high.data(),2);
    split(s.splitters[5],low.data(),high.data(),1);
    const float band5=energy(s.bands[5],high.data(),1);
    const float band6=energy(s.bands[6],low.data(),1,false);
    const float feature=(band6+band1+band0+band2+band3+band4+band5)*0.14285715f;
    bool trigger=false;
    if(feature>0.3f&&s.cooldown==0&&threshold<power){trigger=true;s.cooldown=150;}
    if(s.cooldown==0){s.cooldown=0;return false;}
    --s.cooldown;return trigger;
}
} // namespace reloaded::dsp::doubler
