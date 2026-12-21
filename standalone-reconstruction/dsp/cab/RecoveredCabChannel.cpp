#include "RecoveredCabChannel.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
void gainStereo(float* l,float* r,GainState& state)noexcept{
    std::array<float,32> envelope;renderGainBlock32(envelope.data(),state);
    for(unsigned i=0;i<32;++i){l[i]=envelope[i]*l[i];r[i]=envelope[i]*r[i];}
}
void finishSelection(CabinetChannelState& s)noexcept{
    if(s.currentCabinet==s.requestedCabinet)return;
    const auto& old=s.cabinetGain[s.currentCabinet];
    if(std::fabs(old.target-old.current)<=1.e-5f||old.remainingSamples<=0.f){
        s.currentCabinet=s.requestedCabinet;s.transitionPending=0;
        setGainTarget(s.cabinetGain[s.currentCabinet],s.selectionTiming,1.f);
    }
}
}
void setCabinetChannelSelection(CabinetChannelState& s,unsigned cabinet)noexcept{
    if(s.transitionPending){
        if(s.currentCabinet!=s.requestedCabinet){
            s.currentCabinet=s.requestedCabinet;
            setGainTarget(s.cabinetGain[s.currentCabinet],s.selectionTiming,1.f);
        }
        s.transitionPending=0;
    }
    if(s.requestedCabinet!=cabinet){
        s.requestedCabinet=cabinet;
        for(unsigned c=0;c<3;++c)if(c!=cabinet)setGainTarget(s.cabinetGain[c],s.selectionTiming,0.f);
        s.transitionPending=1;
    }
}
void processCabinetChannelBlock32(float* left,float* right,CabinetChannelState& s)noexcept{
    std::array<std::array<float,32>,3> l,r;
    for(unsigned c=0;c<3;++c){std::memcpy(l[c].data(),left,128);std::memcpy(r[c].data(),right,128);}
    processMicBlock32(l[s.currentCabinet].data(),r[s.currentCabinet].data(),nullptr,s.cabinets[s.currentCabinet]);
    for(unsigned c=0;c<3;++c)gainStereo(l[c].data(),r[c].data(),s.cabinetGain[c]);
    for(unsigned i=0;i<32;++i){
        // Source zeros output, then adds all three slot buffers in order.
        left[i]=0.f+l[0][i];left[i]=left[i]+l[1][i];left[i]=left[i]+l[2][i];
        right[i]=0.f+r[0][i];right[i]=right[i]+r[1][i];right[i]=right[i]+r[2][i];
    }
    finishSelection(s);
}
} // namespace reloaded::dsp::cab
