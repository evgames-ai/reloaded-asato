#include "RecoveredTapePrimitives.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
float f32(std::uint32_t bits) noexcept {float value;std::memcpy(&value,&bits,4);return value;}
void biquad32(float* samples,ModulationFilter& f) noexcept {
    const auto& c=f.coefficients;
    for (unsigned i=0;i<32;++i) {
        const float x=samples[i];
        const float y=x*c[0]+f.history[0];
        f.history[0]=(x*c[1]-y*c[3])+f.history[1];
        f.history[1]=x*c[2]-y*c[4];
        samples[i]=y;
    }
}
}
void applyTapeSourceGain32(float* audio,SourceGain20& s) noexcept {
    GainState gain{s.current,s.target,s.remaining};
    processGainBlock32(audio,gain);
    s.current=gain.current;s.target=gain.target;s.remaining=gain.remainingSamples;
}
void setTapeSourceGainTarget(SourceGain20& s,float target) noexcept {
    GainState gain{s.current,s.target,s.remaining};
    setGainTarget(gain,{s.sampleRate,s.milliseconds},target);
    s.current=gain.current;s.target=gain.target;s.remaining=gain.remainingSamples;
}
void snapTapeSourceGain(SourceGain20& s) noexcept {s.current=s.target;s.remaining=0.0f;}
void applyTapeStereoSourceGain32(float* left,float* right,SourceGain20& s) noexcept {
    std::array<float,32> values;GainState gain{s.current,s.target,s.remaining};
    renderGainBlock32(values.data(),gain);
    for(unsigned j=0;j<32;++j){left[j]=values[j]*left[j];right[j]=values[j]*right[j];}
    s.current=gain.current;s.target=gain.target;s.remaining=gain.remainingSamples;
}
void processTapeStereoBandBlock32(float* left,float* right,TapeStereoBand& s) noexcept {
    biquad32(left,s.filters[0]);biquad32(right,s.filters[1]);
    for(unsigned j=0;j<32;++j){left[j]=s.filters[0].scale*left[j];right[j]=s.filters[1].scale*right[j];}
    applyTapeStereoSourceGain32(left,right,s.gain);
}

void processTapeGateBlock32(float* audio,const float* detector,TapeGateState& s) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::array<float,32> fast,slow;
    for (unsigned i=0;i<32;++i) {
        const float power=detector[i]*detector[i];
        s.fastPower=(s.fastPower-power)*s.fastCoefficient+power;
        s.slowPower=(s.slowPower-power)*s.slowCoefficient+power;
        fast[i]=s.fastPower;slow[i]=s.slowPower;
    }
    for (unsigned i=0;i<32;++i) {
        if (s.thresholdPower<fast[i] || s.thresholdPower<slow[i])
            s.envelope=(s.envelope-1.0f)*s.openingCoefficient+1.0f;
        else s.envelope=s.envelope*s.closingCoefficient;
        audio[i]=s.envelope*audio[i];
    }
}

void resetTapeGate(TapeGateState& s,float thresholdDb) noexcept {
    s={f32(0x3f7fe4b3),f32(0x3f7fbbc5),f32(0x3f7f779c),f32(0x3f7fbbc5),0,0,0,0};
    setTapeGateThresholdDb(s,thresholdDb);
}
bool setTapeGateThresholdDb(TapeGateState& s,float db) noexcept {
    if (!(db>=-120.0f && db<=0.0f)) return false;
    s.thresholdPower=amps::pow10ForAudio(db*.1f);
    return true;
}

void processTapeTwoBandMonoBlock32(float* audio,TapeTwoBandMonoState& s) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    for (int band=1;band>=0;--band) {
        auto& b=s.bands[band];
        biquad32(audio,b.filter);
        for (unsigned i=0;i<32;++i) audio[i]=b.filter.scale*audio[i];
        applyTapeSourceGain32(audio,b.gain);
    }
}

void readTapeHeadBlock32(float* mono,TapeFractionalReader& s) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    constexpr float epsilon=0x1.5d867cp-18f; // source 0x36aec33e, 5.208333e-6
    for (int i=0;i<32;++i) {
        const float target=s.targetMilliseconds,old=s.currentMilliseconds;
        float coefficient=0;
        if (target>old) coefficient=s.upCoefficient;
        else if (old>target) coefficient=s.downCoefficient;
        float current=(target-old)*coefficient+old;
        s.currentMilliseconds=current;
        if (std::fabs(current-s.lastMilliseconds)<epsilon
            && std::fabs(current-target)>epsilon) {
            std::uint32_t bits;std::memcpy(&bits,&current,4);
            if (current<target) ++bits;
            else if (current>target && current>0) --bits;
            std::memcpy(&current,&bits,4);
            s.currentMilliseconds=current;
        }
        const float samples=(current*.001f)*s.sampleRate;
        const auto integer=static_cast<std::int32_t>(samples);
        const float fraction=std::fmin(1.0f,std::fmax(0.0f,samples-static_cast<float>(integer)));
        auto read=s.ring->writeIndex-integer+i,previous=read-1;
        if (read<0) read+=s.ring->size;
        if (previous<0) previous+=s.ring->size;
        mono[i]=(1.0f-fraction)*s.ring->samples[read]+fraction*s.ring->samples[previous];
        s.lastMilliseconds=current;
    }
}

void setTapeHeadPanAndLevel(TapeHeadParameters& s,float pan,float level) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    s.pan=pan;s.level=level;
    const float position=pan*.005f+.5f;
    const float right=std::fmin(1.0f,position*2.0f);
    const float left=std::fmin(1.0f,(1.0f-position)*2.0f);
    setTapeSourceGainTarget(s.left,left*level);
    setTapeSourceGainTarget(s.right,right*level);
}
void prepareTapeFractionalReader(TapeFractionalReader& s,TapeRingDescriptor& ring,
                                float rate,float ms) noexcept {
    s={&ring,ms,ms,0,rate,rate,.5f,.5f,1.0f/(rate*.5f),1.0f/(rate*.5f),ms};
}
} // namespace reloaded::dsp::timefx::tape
