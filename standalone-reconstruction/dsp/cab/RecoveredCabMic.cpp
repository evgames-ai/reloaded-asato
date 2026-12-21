#include "RecoveredCabMic.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
float f32(std::uint32_t bits)noexcept{float x;std::memcpy(&x,&bits,4);return x;}
void stereoGain(float* left,float* right,GainState& state)noexcept{
    std::array<float,32> gains;
    renderGainBlock32(gains.data(),state);
    for(unsigned i=0;i<32;++i){left[i]=gains[i]*left[i];right[i]=gains[i]*right[i];}
}
}
void setMicLevel(MicDSPState& s,float db)noexcept{
    const float difference=db-6.f;
    s.levelAmplitude=amps::pow10ForAudio(difference*.05f);
    setGainTarget(s.levelPhase,s.timing,s.levelAmplitude*s.phaseSign);
}
void setMicPhase(MicDSPState& s,bool invert)noexcept{
    s.phaseSign=invert?-1.f:1.f;
    setGainTarget(s.levelPhase,s.timing,s.phaseSign*s.levelAmplitude);
}
void setMicPanAndStereo(MicDSPState& s,float pan,bool stereo)noexcept{
    s.pan=pan;s.stereo=stereo?1u:0u;
    if(stereo){
        setGainTarget(s.panLeft,s.timing,f32(0x3f353bf3));
        setGainTarget(s.panRight,s.timing,f32(0x3f353bf3));
        setGainTarget(s.rightInput,s.timing,1.f);
        setGainTarget(s.leftToRight,s.timing,0.f);
    }else{
        setGainTarget(s.rightInput,s.timing,0.f);
        setGainTarget(s.leftToRight,s.timing,1.f);
        const float plus=1.f+pan;
        const float r=plus*.5f,l=1.f-r;
        const float leftProduct=l*f32(0x3f54efbd);
        const float leftScale=f32(0x3fea77df)-leftProduct;
        const float rightProduct=r*f32(0x3f54efbd);
        const float rightScale=f32(0x3fea77df)-rightProduct;
        setGainTarget(s.panLeft,s.timing,leftScale*l);
        setGainTarget(s.panRight,s.timing,rightScale*r);
    }
}
void processMicBlock32(float* left,float* right,float* room,MicDSPState& s)noexcept{
    processGainBlock32(right,s.rightInput);
    std::array<float,32> a,b;
    processFIRBlock32(left,a.data(),s.convolution[0]);
    processFIRBlock32(right,b.data(),s.convolution[1]);
    processGainBlock32(a.data(),s.loaderGain[0]);
    processGainBlock32(b.data(),s.loaderGain[1]);
    stereoGain(a.data(),b.data(),s.levelPhase);
    std::array<float,32> merge;
    renderGainBlock32(merge.data(),s.leftToRight);
    for(unsigned i=0;i<32;++i){
        const float product=merge[i]*a[i];
        b[i]=product+b[i];
        if(room!=nullptr)room[i]=b[i]+a[i];
    }
    processGainBlock32(a.data(),s.panLeft);processGainBlock32(b.data(),s.panRight);
    std::memcpy(left,a.data(),sizeof(a));std::memcpy(right,b.data(),sizeof(b));
}
} // namespace reloaded::dsp::cab
