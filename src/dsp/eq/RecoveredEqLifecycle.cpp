#include "RecoveredEqLifecycle.hpp"
#include "../amps/RecoveredAmpPower.hpp"

namespace reloaded::dsp::eq {
void prepareEqBankSourceSelected48k(const EqBankParameters& p,EqBankState& s) noexcept {
    s=EqBankState{};
    constexpr float frequencies[]{65,125,250,500,1000,2000,4000,8000,16000,20,20000};
    constexpr RecoveredFilterType types[]{RecoveredFilterType::lowShelfSecond,
        RecoveredFilterType::peak,RecoveredFilterType::peak,RecoveredFilterType::peak,
        RecoveredFilterType::peak,RecoveredFilterType::peak,RecoveredFilterType::peak,
        RecoveredFilterType::peak,RecoveredFilterType::highShelfSecond,
        RecoveredFilterType::highpassSecond,RecoveredFilterType::lowpassSecond};
    //57b270's zero-storage numeric constructor has zero gain, including HP/LP
    // where gain is unused. The later private callbacks write only the nine
    // tone-band targets.57cea0 forces current=target BEFORE those callbacks.
    for(unsigned i=0;i<11;++i) {
        auto& b=s.dynamic.bands[i];
        b.frequency=b.currentFrequency=frequencies[i];
        b.q=b.currentQ=0x1.6a0902p-1f;
        b.linearGain=b.currentGain=0.f;
        b.type=types[i];b.changedFlags=0;b.smoothing=.005f;
        s.dynamic.cascade.coefficients[i]=makeRecoveredFilterCoefficients(
            b.type,b.frequency,b.q,b.linearGain,48000.f);
        for(unsigned channel=0;channel<2;++channel) {
            auto& stage=s.dynamic.cascade.channels[channel][i];
            stage.z1=stage.z2=0.f;
            // Constructor gains0→source prepare wet1/dry0, snapped.
            stage.wet={1.f,1.f,0.f};stage.dry={0.f,0.f,0.f};
        }
    }
    // The bank starts enabled. Its public cold bypass callback57c110 runs
    // after prepare and before the11 private controls, so a true target starts
    // the source's sequential50ms fade rather than snapping straight to dry.
    s.bypass.current=s.bypass.requested=s.bypass.transitioning=s.bypass.reserved=0;
    s.bypass.wet={1.f,1.f,0.f};s.bypass.dry={0.f,0.f,0.f};
    s.bypass.wetTiming=s.bypass.dryTiming={48000.f,50.f};
    if(p.bypassed) {
        s.bypass.requested=1;s.bypass.transitioning=1;
        setGainTarget(s.bypass.wet,s.bypass.wetTiming,0.f);
    }
    for(unsigned i=0;i<9;++i)s.dynamic.bands[i].linearGain=amps::pow10ForAudio(p.bandDecibels[i]*.05f);
    s.dynamic.bands[9].frequency=p.highpass;s.dynamic.bands[10].frequency=p.lowpass;
    const GainTiming inner{48000.f,10.f};
    for(unsigned i=9;i<11;++i) {
        const bool bypass=i==9?p.highpass<=20.f:p.lowpass>=20000.f;
        //57c320 always writes its flag and visits both channel gain targets.
        // No extra flag storage is needed after this fresh prepare: the audio
        // path and subsequent parameter updates use these gain states.
        for(unsigned channel=0;channel<2;++channel) {
            auto& stage=s.dynamic.cascade.channels[channel][i];
            setGainTarget(stage.wet,inner,bypass?0.f:1.f);
            setGainTarget(stage.dry,inner,bypass?1.f:0.f);
        }
    }
}
}
