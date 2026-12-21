#include "RecoveredRoomFDN.hpp"
#include "../RecoveredGain.hpp"
#include "../RecoveredFilterMath.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
template<std::size_t N>void ringCopy(float* destination,const std::array<float,N>& ring,std::uint32_t& index)noexcept{
    const auto first=std::min(32u,std::uint32_t(N)-index),second=32u-first;
    std::memcpy(destination,ring.data()+index,first*4);std::memcpy(destination+first,ring.data(),second*4);
    index=second?second:index+32u;
}
template<std::size_t N>void ringWrite(std::array<float,N>& ring,std::uint32_t& index,const float* source)noexcept{
    const auto first=std::min(32u,std::uint32_t(N)-index),second=32u-first;
    std::memcpy(ring.data()+index,source,first*4);std::memcpy(ring.data(),source+first,second*4);
    index=second?second:index+32u;
}
void gain(float* samples,timefx::Smoother20& s)noexcept{
    GainState state{s.current,s.target,s.remainingSamples};processGainBlock32(samples,state);
    s.current=state.current;s.target=state.target;s.remainingSamples=state.remainingSamples;
}
void modulatedRead(float* output,RoomModulatedDelay& s,float* phase,float& last,
                   float increment,float depth,float spread)noexcept{
    constexpr float twoPi=0x1.921fb6p+2f;
    *phase=std::fmod(*phase+increment,twoPi);
    const float wave=crtFilterSin(*phase)*.5f-.5f;
    const float difference=wave-last,step=difference*.03125f;
    float value=last;last=wave;
    const float spreadProduct=spread*.5f;
    for(unsigned i=0;i<32;++i){
        value=value+step;
        const float modulated=depth*value+spreadProduct;
        const float time=std::fmax(modulated+s.delayMilliseconds,s.minimumMilliseconds);
        const float scaled=time*.001f;
        const float samples=s.sampleRate*scaled;
        const float integral=std::floor(samples),fraction=samples-integral;
        const int position=int(i)-int(integral)+int(s.writeIndex);
        const auto a=unsigned(position+16384)&16383u,b=unsigned(position+16383)&16383u;
        const float first=(1.f-fraction)*s.ring[a];
        const float second=fraction*s.ring[b];output[i]=first+second;
    }
}
}
void processRoomFDNBlock32(const float* mono,float* left,float* right,RoomFDNState& s)noexcept{
    std::fill(left,left+32,0.f);std::fill(right,right+32,0.f);
    for(unsigned tap=0;tap<6;++tap)ringCopy(s.tapped[tap+1].data(),s.ring,s.read[tap]);
    modulatedRead(s.tapped[0].data(),s.modulated[0],&s.phase[0],s.lastLFO[0],s.phaseIncrement,s.modulationDepth,s.modulationSpread);
    modulatedRead(s.tapped[7].data(),s.modulated[1],&s.phase[1],s.lastLFO[1],s.phaseIncrement,s.modulationDepth,s.modulationSpread);
    for(auto& branch:s.feedback)branch.fill(0.f);
    for(unsigned tap=0;tap<8;++tap)for(unsigned i=0;i<32;++i){
        const float l=s.outputLeftWeight[tap]*s.tapped[tap][i];left[i]=l+left[i];
        const float r=s.outputRightWeight[tap]*s.tapped[tap][i];right[i]=r+right[i];
    }
    for(unsigned branch=0;branch<8;++branch)for(unsigned tap=0;tap<8;++tap)for(unsigned i=0;i<32;++i){
        const float contribution=s.matrix[branch][tap]*s.tapped[tap][i];
        s.feedback[branch][i]=contribution+s.feedback[branch][i];
    }
    const float inverseBlend=1.f-s.dampingBlend;
    for(unsigned branch=0;branch<8;++branch){
        auto filtered=s.feedback[branch];processRoomDampingBlock32(filtered.data(),s.damping[branch]);
        for(unsigned i=0;i<32;++i){
            const float filteredContribution=inverseBlend*filtered[i];
            const float originalContribution=s.dampingBlend*s.feedback[branch][i];
            s.feedback[branch][i]=filteredContribution+originalContribution;
        }
    }
    for(unsigned branch=0;branch<8;++branch){
        gain(s.feedback[branch].data(),s.gains[branch]);
        for(unsigned i=0;i<32;++i){
            const float weighted=s.inputWeight[branch]*mono[i];
            const float contribution=weighted*inverseBlend;
            s.feedback[branch][i]=contribution+s.feedback[branch][i];
        }
    }
    for(unsigned branch=0;branch<6;++branch)ringWrite(s.ring,s.write[branch],s.feedback[branch+1].data());
    ringWrite(s.modulated[0].ring,s.modulated[0].writeIndex,s.feedback[0].data());
    ringWrite(s.modulated[1].ring,s.modulated[1].writeIndex,s.feedback[7].data());
}
} // namespace reloaded::dsp::cab
