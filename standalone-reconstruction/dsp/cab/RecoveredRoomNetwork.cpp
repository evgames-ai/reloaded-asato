#include "RecoveredRoomNetwork.hpp"
#include "../RecoveredGain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::cab {
namespace {
#include "RoomEarlyTables.inc"
float literal(std::uint32_t u)noexcept{float f;std::memcpy(&f,&u,4);return f;}
void resetTarget(timefx::Smoother20& g,float target,float fs)noexcept{
    GainState s{g.current,g.target,g.remainingSamples};setGainTarget(s,{fs,g.smoothingMilliseconds},target);
    g.sampleRate=fs;g.target=s.target;g.current=s.target;g.remainingSamples=0.f;
}
}
void initializeRoomNetwork(RoomNetworkState& s)noexcept{
    std::memset(&s,0,sizeof(s));initializeRoomFDN(s.fdn);
    s.predelay.sampleRate=48000.f;
    for(auto& g:s.predelay.gains)g={48000.f,100.f,0.f,0.f,0.f};
    for(unsigned i=0;i<4;++i)s.diffusers[i].coefficient=literal(i%2?0xbf1e353f:0x3f1e353f);
    s.earlyGain=s.lateGain=s.diffusion=s.earlyFeedback=.5f;
    std::memcpy(s.timesLeft.data(),roomEarlyTableWords,sizeof(roomEarlyTableWords));
}
bool prepareRoomNetwork(RoomNetworkState& s,const RoomNetworkParameters& p)noexcept{
    const float fs=p.fdn.sampleRate;
    if(!(std::isfinite(p.predelayMilliseconds)&&p.predelayMilliseconds>=0.f&&p.predelayMilliseconds<=250.f&&
        std::isfinite(p.diffusion)&&p.diffusion>=0.f&&p.diffusion<=1.f&&
        std::isfinite(p.earlyFeedback)&&p.earlyFeedback>=0.f&&p.earlyFeedback<=1.f))return false;
    // Validate before mutating any network state.
    const auto& f=p.fdn;
    if(!(std::isfinite(fs)&&fs>=8000.f&&fs<=96000.f&&std::isfinite(f.decaySeconds)&&f.decaySeconds>=.1f&&f.decaySeconds<=20.f&&
        std::isfinite(f.lowFrequency)&&f.lowFrequency>0.f&&f.lowFrequency<fs*.5f&&std::isfinite(f.highFrequency)&&f.highFrequency>0.f&&f.highFrequency<fs*.5f&&
        std::isfinite(f.lowDecayDecibels)&&f.lowDecayDecibels>=-60.f&&f.lowDecayDecibels<=0.f&&std::isfinite(f.highDecayDecibels)&&f.highDecayDecibels>=-60.f&&f.highDecayDecibels<=0.f&&
        std::isfinite(f.modulationRate)&&f.modulationRate>=0.f&&f.modulationRate<=10.f&&std::isfinite(f.modulationDepth)&&f.modulationDepth>=0.f&&f.modulationDepth<=5.f))return false;
    s.diffusion=p.diffusion;s.earlyFeedback=p.earlyFeedback;
    auto& pd=s.predelay;pd.sampleRate=fs;
    const float milliseconds=std::fmax(p.predelayMilliseconds,1.f)+1.333f;
    const auto delay=std::max(32u,unsigned(std::floor((milliseconds*.001f)*fs)));
    pd.delay.fill(delay);pd.activeHead=0;pd.pending=0;
    resetTarget(pd.gains[0],1.f,fs);resetTarget(pd.gains[1],0.f,fs);pd.ring.fill(0.f);
    const float delays[]{.002832f,.001534f,.000952f,.000284f};
    for(unsigned i=0;i<4;++i){auto& d=s.diffusers[i];
        d.writeIndex=0;d.readIndex=256u-std::min(255u,unsigned(std::floor(fs*delays[i])));d.ring.fill(0.f);}
    for(unsigned i=0;i<16;++i){
        s.early.gainLeft[i]=s.gainsLeft[i];s.early.gainRight[i]=s.gainsRight[i];
        s.early.readLeft[i]=16384u-64u-unsigned(std::floor((.001f*s.timesLeft[i])*fs));
        s.early.readRight[i]=16384u-64u-unsigned(std::floor((.001f*s.timesRight[i])*fs));
    }
    s.early.writeLeft=s.early.writeRight=16384;s.early.ringLeft.fill(0.f);s.early.ringRight.fill(0.f);
    return prepareRoomFDN(s.fdn,p.fdn);
}
void processRoomNetworkBlock32(const float* inL,const float* inR,float* l,float* r,RoomNetworkState& s)noexcept{
    for(unsigned i=0;i<32;++i)s.mono[i]=(inL[i]+inR[i])*.5f;
    timefx::processPredelayBlock32(s.mono.data(),s.predelay);
    timefx::processStereoTap16Block32(s.earlyLeft.data(),s.earlyRight.data(),s.mono.data(),s.early);
    const float inverse=1.f-s.diffusion;
    processRoomAllpassBlock32(s.mono.data(),s.diffused.data(),s.diffusers[0]);
    for(unsigned i=1;i<4;++i)processRoomAllpassBlock32(s.diffused.data(),s.diffused.data(),s.diffusers[i]);
    const float earlyScale=s.earlyFeedback*1.5f;
    for(unsigned i=0;i<32;++i){
        const float diffused=s.diffusion*s.diffused[i];
        const float direct=inverse*s.mono[i];
        const float combined=diffused+direct;
        const float early=(s.earlyRight[i]+s.earlyLeft[i])*earlyScale;
        s.excitation[i]=combined+early;
    }
    processRoomFDNBlock32(s.excitation.data(),l,r,s.fdn);
    for(unsigned i=0;i<32;++i){l[i]=s.lateGain*l[i];r[i]=s.lateGain*r[i];}
    for(unsigned i=0;i<32;++i){
        const float earlyL=s.earlyGain*s.earlyLeft[i],earlyR=s.earlyGain*s.earlyRight[i];
        l[i]=earlyL+l[i];r[i]=earlyR+r[i];
    }
}
} // namespace reloaded::dsp::cab
