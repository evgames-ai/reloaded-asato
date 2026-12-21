#include "RecoveredRoomPrepare.hpp"
#include "RecoveredCabPower.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include "../RecoveredFilterMath.hpp"
#include "../RecoveredGain.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
#include "RoomFdnTables.inc"
constexpr float twoPi=0x1.921fb6p+2f;
bool valid(const RoomFDNParameters& p)noexcept{
    return std::isfinite(p.sampleRate)&&p.sampleRate>=8000.f&&p.sampleRate<=96000.f&&
        std::isfinite(p.decaySeconds)&&p.decaySeconds>=.1f&&p.decaySeconds<=20.f&&
        std::isfinite(p.lowFrequency)&&p.lowFrequency>0.f&&p.lowFrequency<p.sampleRate*.5f&&
        std::isfinite(p.highFrequency)&&p.highFrequency>0.f&&p.highFrequency<p.sampleRate*.5f&&
        std::isfinite(p.lowDecayDecibels)&&p.lowDecayDecibels>=-60.f&&p.lowDecayDecibels<=0.f&&
        std::isfinite(p.highDecayDecibels)&&p.highDecayDecibels>=-60.f&&p.highDecayDecibels<=0.f&&
        std::isfinite(p.modulationRate)&&p.modulationRate>=0.f&&p.modulationRate<=10.f&&
        std::isfinite(p.modulationDepth)&&p.modulationDepth>=0.f&&p.modulationDepth<=5.f;
}
void setGain(timefx::Smoother20& gain,float value)noexcept{
    GainState state{gain.current,gain.target,gain.remainingSamples};
    setGainTarget(state,{gain.sampleRate,gain.smoothingMilliseconds},value);
    gain.current=state.current;gain.target=state.target;gain.remainingSamples=state.remainingSamples;
}
void decay(RoomFDNState& s,float seconds)noexcept{
    s.controlMilliseconds=seconds;
    if((s.controlFlags&255u)!=0)return;
    const float denominator=seconds*s.controlSampleRate;
    const float exponent=(-60.f/denominator)*.05f;
    const float base=amps::pow10ForAudio(exponent);
    for(unsigned i=0;i<8;++i){
        const float samples=(.001f*s.delayMilliseconds[i])*s.controlSampleRate;
        const float target=cabPowerNearOne(base,samples);s.gainTargets[i]=target;setGain(s.gains[i],target);
    }
}
void damping(RoomFDNState& s,float frequency,float attenuation,bool high)noexcept{
    const float base=amps::pow10ForAudio((attenuation/s.controlSampleRate)*.05f);
    const float angle=frequency*twoPi;
    for(unsigned i=0;i<8;++i){
        auto& f=s.damping[i];
        const float power=cabPowerNearOne(base,(.001f*s.delayMilliseconds[i])*s.controlSampleRate);
        const float tangent=crtFilterTan((angle*f.sampleRate)*.5f);
        const float root=std::sqrt(power);
        if(!high){
            const float inverse=1.f/(root+tangent);
            f.firstA1=(tangent-root)*inverse;
            f.firstB1=(tangent*power-root)*inverse;
            f.firstB0=(tangent*power+root)*inverse;
        }else{
            const float product=root*tangent;
            const float inverse=1.f/(product+1.f);
            f.secondA1=(product-1.f)*inverse;
            f.secondB1=(product-power)*inverse;
            f.secondB0=(product+power)*inverse;
        }
    }
}
}
void initializeRoomFDN(RoomFDNState& s)noexcept{
    std::memset(&s,0,sizeof(s));
    std::memcpy(s.delayMilliseconds.data(),roomFdnTableWords,sizeof(roomFdnTableWords));
    s.sampleRate=s.controlSampleRate=48000.f;s.controlMilliseconds=5.f;s.modulationSpread=2.f;
    for(auto& d:s.modulated){d.sampleRate=48000.f;d.delayMilliseconds=1.f;d.minimumMilliseconds=32.f/48000.f;}
    for(auto& f:s.damping)f.sampleRate=1.f/48000.f;
    for(auto& g:s.gains)g={48000.f,10.f,0.f,0.f,0.f};
}
bool prepareRoomFDN(RoomFDNState& s,const RoomFDNParameters& p)noexcept{
    if(!valid(p))return false;
    s.controlMilliseconds=p.decaySeconds;s.modulationDepth=p.modulationDepth;s.controlSampleRate=p.sampleRate;
    s.sampleRate=p.sampleRate;s.modulationRate=p.modulationRate;
    s.phaseIncrement=(p.modulationRate*(twoPi*32.f))/p.sampleRate;
    for(unsigned i=0;i<2;++i){s.phase[i]=(float(i)*twoPi)*.5f;s.lastLFO[i]=crtFilterSin(s.phase[i])*.5f-.5f;}
    for(unsigned i=0;i<2;++i){
        auto& d=s.modulated[i];d.sampleRate=p.sampleRate;d.minimumMilliseconds=32000.f/p.sampleRate;
        const float delay=std::fmax(s.delayMilliseconds[i?7:0]+1.333f,d.minimumMilliseconds);
        const float samples=i?((delay*.001f)*d.sampleRate):((d.sampleRate*delay)*.001f);
        d.delayMilliseconds=(std::round(samples)*1000.f)/d.sampleRate;
        d.ring.fill(0.f);d.writeIndex=0;
    }
    std::array<int,7> n{};
    for(unsigned i=1;i<=6;++i)n[i]=int(std::round((.001f*s.delayMilliseconds[i])*p.sampleRate));
    s.write[0]=262144;
    int cumulative=0;
    for(unsigned i=1;i<6;++i){cumulative+=n[i];s.write[i]=std::uint32_t(262144-int(i)*128-cumulative);}
    for(unsigned i=0;i<5;++i)s.read[i]=s.write[i+1]+64;
    s.read[5]=std::uint32_t(int(s.write[5])-64-n[6]);s.ring.fill(0.f);
    for(auto& f:s.damping){f.sampleRate=1.f/p.sampleRate;f.previousInput=f.previousOutput=f.previousIntermediate=0.f;}
    damping(s,p.lowFrequency,p.lowDecayDecibels,false);damping(s,p.highFrequency,p.highDecayDecibels,true);
    decay(s,p.decaySeconds);s.controlFlags&=0xffffff00u;s.dampingBlend=0.f;decay(s,p.decaySeconds);
    for(unsigned i=0;i<8;++i){auto& gain=s.gains[i];gain.sampleRate=48000.f;setGain(gain,s.gainTargets[i]);gain.current=gain.target;gain.remainingSamples=0.f;}
    return true;
}
} // namespace reloaded::dsp::cab
