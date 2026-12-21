#include "RecoveredDoublerGraphMute.hpp"
#include <algorithm>

namespace reloaded::dsp::doubler {
namespace {
float next(DoublerGraphGain32& g) noexcept {
    const float v=std::max(g.lower,std::min(g.upper,g.current+g.step));g.current=v;return v;
}
void finish(DoublerGraphGain32& g) noexcept {
    if(g.step!=0.0f&&g.current==std::max(g.lower,std::min(g.upper,g.current+g.step))){g.current=g.target;g.upper=g.target;g.lower=g.target;g.step=0;}
}
}
void setDoublerGraphGainTarget(DoublerGraphGain32& g,float target) noexcept {
    if(target==g.target)return;
    g.length=std::max(1.0f,g.length);
    if(g.length==1.0f||target==g.current){g.current=target;g.target=target;g.lower=target;g.upper=target;g.step=0;return;}
    g.step=(target-g.current)/g.length;g.target=target;
    if(g.step<=0.0f){g.upper=g.current;g.lower=target;}else{g.upper=target;g.lower=g.current;}
    finish(g);
}
void prepareDoublerGraphGain(DoublerGraphGain32& g,float rate,float value,float seconds) noexcept {
    g.current=value;g.target=value;g.step=0;g.lower=value;g.upper=value;g.seconds=std::max(seconds,0.0f);g.sampleRate=rate;g.length=std::max(1.0f,rate*g.seconds);
}
void applyDoublerGraphGainBlock32(float* audio,DoublerGraphGain32& g) noexcept {
    for(unsigned i=0;i<32;++i)audio[i]=next(g)*audio[i];finish(g);
}
void renderDoublerGraphGainBlock32(float* gains,DoublerGraphGain32& g) noexcept {
    for(unsigned i=0;i<32;++i)gains[i]=next(g);finish(g);
}
void applyDoublerGraphStereoBlock32(float* left,float* right,std::array<DoublerGraphGain32,2>& gains) noexcept {
    applyDoublerGraphGainBlock32(left,gains[0]);applyDoublerGraphGainBlock32(right,gains[1]);
}
void prepareDoublerGraphMute(DoublerGraphMuteState& s,bool muted,float rate) noexcept {
    s.muted=muted;s.dirty=true;s.reserved.fill(0);
    for(auto& g:s.dry)prepareDoublerGraphGain(g,rate,0);
    for(auto& g:s.wet)prepareDoublerGraphGain(g,rate,muted?0.0f:1.0f);
    for(auto& g:s.pre)prepareDoublerGraphGain(g,rate,muted?0.0f:1.0f);
}
void setDoublerGraphMuted(DoublerGraphMuteState& s,bool muted) noexcept {
    if(s.muted!=muted){s.muted=muted;s.dirty=true;}
}
bool beginDoublerGraphMuteBlock32(float* left,float* right,DoublerGraphMuteState& s,DoublerGraphMuteScratch& scratch) noexcept {
    std::copy_n(left,32,scratch.originalLeft.data());std::copy_n(right,32,scratch.originalRight.data());
    if(s.dirty){s.dirty=false;
        for(auto& g:s.dry)setDoublerGraphGainTarget(g,0);
        for(auto& g:s.wet)setDoublerGraphGainTarget(g,s.muted?0.0f:1.0f);
        for(auto& g:s.pre)setDoublerGraphGainTarget(g,s.muted?0.0f:1.0f);
    }
    const bool running=s.wet[0].step!=0.0f||s.wet[0].current!=0.0f;
    if(running)applyDoublerGraphStereoBlock32(left,right,s.pre);
    return running;
}
void finishDoublerGraphMuteBlock32(float* left,float* right,DoublerGraphMuteState& s,const DoublerGraphMuteScratch& scratch) noexcept {
    applyDoublerGraphGainBlock32(left,s.wet[0]);applyDoublerGraphGainBlock32(right,s.wet[1]);
    for(unsigned i=0;i<32;++i)left[i]=next(s.dry[0])*scratch.originalLeft[i]+left[i];finish(s.dry[0]);
    for(unsigned i=0;i<32;++i)right[i]=next(s.dry[1])*scratch.originalRight[i]+right[i];finish(s.dry[1]);
}
void processDoublerGraphMutedBlock32(float* left,float* right,RecoveredDoubler& d,DoublerGraphMuteState& s) noexcept {
    DoublerGraphMuteScratch scratch;d.advanceControls();
    if(beginDoublerGraphMuteBlock32(left,right,s,scratch))d.processBlock32(left,right,right);
    finishDoublerGraphMuteBlock32(left,right,s,scratch);
}
} // namespace reloaded::dsp::doubler
