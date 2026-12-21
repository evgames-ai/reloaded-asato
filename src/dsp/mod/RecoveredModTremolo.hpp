#pragma once
#include "RecoveredModControl.hpp"
#include "../RecoveredGain.hpp"

namespace reloaded::dsp::mod {
struct ModPrimaryVoiceState {
    float output=0.f,level=1.f,baseline=0.f,phase=0.f,increment=0.f;
    float phaseOffset=0.f,reportedPhase=0.f,shiftedPhase=0.f;
    float levelTarget=1.f,levelRise=1.f,levelFall=1.f;
    ModCosineWaveState wave;
    ModSlewState slew;
};
// Actual14218efd0 primary-voice path with shape0, no optional modulation
// voices and no waveform crossfade. These restrictions match the public Mod
// Tremolo controls; unsupported hidden waveform IDs are not approximated.
void advanceModPrimaryVoice(ModPrimaryVoiceState&) noexcept;
// Finite Mac phase/wrap/ordered voice-level branches and supplied-input shape0
// wave arithmetic with local system sine and Mac slew with supplied coefficients.
// Failure may follow committed state; no full native/cold-state qualification.
bool advanceModPrimaryVoiceMacWave(ModPrimaryVoiceState&) noexcept;
// 14057c9f0: returns the advanced value. Unlike GainBlock32 it leaves a
// residual current/countdown intact when the epsilon/countdown branch ends.
float advanceModScalarGain(GainState&) noexcept;

struct ModTremoloCoreState {
    ModPrimaryVoiceState voice;
    GainState depth {.5f,.5f,0.f},level {1.f,1.f,0.f};
    GainTiming depthTiming {48000.f,10.f},levelTiming {48000.f,10.f};
    float nativeRate=.5f,intensity=.5f,frequency=3.88f;
};
void prepareModTremoloCore(float sampleRate,float nativeRate,float intensity,ModTremoloCoreState&) noexcept;
void setModTremoloRate(float nativeRate,ModTremoloCoreState&) noexcept;
void setModTremoloIntensity(float intensity,ModTremoloCoreState&) noexcept;
// Selected free-rate primary voice only. The OWN prepared profile shares Fs
// with depthTiming; this does not equate distinct native clock/gain fields.
bool setModTremoloRateMac(float nativeRate,ModTremoloCoreState&) noexcept;
bool setModTremoloFrequencyMac(float hertz,ModTremoloCoreState&) noexcept;
bool setModTremoloVoiceGateMac(float value,ModTremoloCoreState&) noexcept;
bool setModTremoloVoiceRiseMac(float milliseconds,ModTremoloCoreState&) noexcept;
bool setModTremoloVoiceFallMac(float milliseconds,ModTremoloCoreState&) noexcept;
// Mac inner gain callbacks: intensity is normalized[0,1]; level target is the
// separately rounded physical offset+1, with no invented public offset range.
// Duplicate targets succeed and retain target/count. The logical value store
// precedes timing rejection; failures do not promise whole-state rollback.
bool setModTremoloIntensityMac(float intensity,ModTremoloCoreState&) noexcept;
// Optional projection is a disjoint caller-owned scalar. Keeping it separate
// preserves the legacy packet layout while retaining the E11 value store.
bool setModTremoloLevelOffsetMac(float offset,ModTremoloCoreState&,
    float* projectedValue=nullptr) noexcept;
// Fresh48k OWN preparation. Both gain tuples start from zero, receive Mac
// targets/timings, then snap. Mac free-rate mapping and 1000ms voice steps use
// supplied shared Fs. False preserves caller; no public/native cold-state proof.
bool prepareModTremoloCoreMac(float sampleRate,float nativeRate,float intensity,
    ModTremoloCoreState&) noexcept;
// Real per-sample sequence in60a3c0: depth step→wave read→VCA→voice advance.
// Outer selector/bypass, GainMono output and Chorus/Vibrato are separate.
void processModTremoloCoreBlock32(float* samples,ModTremoloCoreState&) noexcept;
bool processModTremoloCoreMacWaveBlock32(float* samples,ModTremoloCoreState&) noexcept;
}
