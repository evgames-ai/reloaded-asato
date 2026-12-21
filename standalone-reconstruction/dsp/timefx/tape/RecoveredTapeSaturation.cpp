#include "RecoveredTapeSaturation.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
#include "RecoveredTapeSaturationLiterals.inc"
float f32(std::uint32_t bits) noexcept {float value;std::memcpy(&value,&bits,4);return value;}
float fastFollowerExp(float x) noexcept {
    const float scaled=x*C145cdfc78;
    if(scaled<C145ce0760)return 0.0f;
    int integer=static_cast<int>(scaled);if(scaled<0.0f)--integer;
    const float fraction=scaled-float(integer);
    const float p0=fraction*C145cdf8b0+C145cdf97c;
    const float p1=p0*fraction+C145cdfab0;
    const float p2=p1*fraction+1.0f;
    return p2*f32(static_cast<std::uint32_t>(integer+127)<<23);
}
float followerLogOnePercent() noexcept {
    std::uint32_t raw;const float x=C145cdf82c;std::memcpy(&raw,&x,4);
    const int exponent=int((raw&0x7f800000u)>>23)-127;
    const float m=f32((raw&0x007fffffu)|0x3f800000u);
    const float p0=m*C145cdf934-C145cdfbc4;
    const float p1=p0*m+C145ce0124;
    const float p2=p1*m+(float(exponent)-C145ce0008);
    return p2*C145cdfab0;
}
}
void setTapeSaturationFollowerTimes(TapeSaturationFollower& f,float attack,float release) noexcept {
    f.attackMilliseconds=std::fmax(attack,C145cdf768);
    f.releaseMilliseconds=std::fmax(release,C145cdf768);
    f.attackCoefficient=fastFollowerExp(followerLogOnePercent()/((f.attackMilliseconds*f.rate)*C145cdf7e0));
    f.releaseCoefficient=fastFollowerExp(followerLogOnePercent()/((f.releaseMilliseconds*f.rate)*C145cdf7e0));
}
void bindTapeSaturationStorage(TapeSaturationState& s,TapeSaturationArena& a) noexcept {
    float* b=a.values.data();s.arenaVector={b,b+596,b+596};
    s.weights[0]=b;s.weights[1]=b+0xc0/4;s.weights[4]=b+0x240/4;s.weights[5]=b+0x3c0/4;
    s.weights[8]=b+0x540/4;s.weights[9]=b+0x5b0/4;s.biases=b+0x650/4;
    s.states={b+0x750/4,b+0x790/4,b+0x7d0/4};
}
void resetTapeSaturation(TapeSaturationState& s,TapeSaturationArena& a,float rate,float drive) noexcept {
    s={};a={};bindTapeSaturationStorage(s,a);
    s.inputGain=s.outputGain=1;s.follower.rate=60.0f;
    s.follower.attackMilliseconds=3000.0f;s.follower.releaseMilliseconds=15000.0f;
    setTapeSaturationFollowerTimes(s.follower,3000.0f,15000.0f);
    s.dcFilter={0,0,f32(0x3f7df3b6),f32(0x3f7ef9db),f32(0xbf7ef9db),f32(0x3f7df3b6)};
    s.wet={rate,10,0,0,0};s.dry={rate,10,1,1,0};
    s.drive=drive;s.previousDrive=drive;s.smoothing=f32(0x38d1b717);s.dirty=1;
    s.dcTarget=s.dcCurrent=f32(0xbc76dcab);
}
bool setTapeSaturationDrive(TapeSaturationState& s,float x) noexcept {
    if(!std::isfinite(x)||x<0||x>1)return false;
    s.drive=x*10.0f;
    s.dcTarget=x>.5f?C145ce059c-((x-.5f)*2.0f)*C145cdf804
                      :C145ce0594-(x*2.0f)*C145cdf7f4;
    return true;
}
bool setTapeSaturationInputDb(TapeSaturationState& s,float db) noexcept {
    if(!std::isfinite(db)||db< -36||db>36)return false;
    s.inputGain=amps::pow10ForAudio(db*.05f);return true;
}
bool setTapeSaturationOutputDb(TapeSaturationState& s,float db) noexcept {
    if(!std::isfinite(db)||db< -36||db>36)return false;
    s.outputGain=amps::pow10ForAudio(db*.05f);return true;
}
void processTapeSaturationBlock32(float* audio,TapeSaturationState& s,TapeSaturationArena& a) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if((s.dirty&255u)!=0){s.dirty&=~255u;loadRecoveredTapeSaturationWeights(a);
        conditionTapeSaturationNetwork(a,s.drive,s.previousDrive,s.dcTarget,s.dcCurrent);
        s.dcCurrent=s.dcTarget;s.follower.rate=60;s.follower.envelope=0;
        setTapeSaturationFollowerTimes(s.follower,s.follower.attackMilliseconds,s.follower.releaseMilliseconds);
    }
    if(s.startupBlocks<14){if(s.startupBlocks==13){setTapeSourceGainTarget(s.wet,1);setTapeSourceGainTarget(s.dry,0);}++s.startupBlocks;}
    const float driveStep=s.smoothing*s.drive,keep=1.0f-s.smoothing;
    std::array<float,32> drive,input,zero{},dry;
    float value=s.previousDrive;
    for(unsigned j=0;j<32;++j){value=value*keep+driveStep;drive[j]=value*C145cdf9bc;}
    s.previousDrive=value;
    for(unsigned j=0;j<32;++j){audio[j]=s.inputGain*audio[j];input[j]=C145ce1900*audio[j];dry[j]=audio[j];}
    processTapeSaturationNetworkBlock32(input.data(),zero.data(),drive.data(),audio,a);
    for(unsigned j=0;j<32;++j){s.dcCurrent=(1.0f-s.smoothing)*s.dcCurrent+s.smoothing*s.dcTarget;audio[j]=audio[j]-s.dcCurrent;}
    for(unsigned j=0;j<32;++j){const float x=audio[j];const float y=x*s.dcFilter[3]+s.dcFilter[0];
        const float z=y*s.dcFilter[5]+x*s.dcFilter[4];s.dcFilter[0]=s.dcFilter[1];s.dcFilter[1]=z;audio[j]=y;}
    for(unsigned j=0;j<32;++j)audio[j]=C145ce1720*audio[j];
    applyTapeSourceGain32(audio,s.wet);applyTapeSourceGain32(dry.data(),s.dry);
    float peak=0;
    for(unsigned j=0;j<32;++j){audio[j]=dry[j]+audio[j];peak=std::fmax(std::fabs(audio[j]),peak);}
    const float absolute=std::fabs(peak);
    const float c=absolute<=s.follower.envelope?s.follower.releaseCoefficient:s.follower.attackCoefficient;
    s.follower.envelope=(s.follower.envelope-absolute)*c+absolute;s.follower.last=s.follower.envelope;
    for(unsigned j=0;j<32;++j)audio[j]=s.outputGain*audio[j];
}
}
