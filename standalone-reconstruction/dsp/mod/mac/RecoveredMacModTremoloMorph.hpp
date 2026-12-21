#pragma once
#include "RecoveredMacModWaveModes.hpp"
#include "RecoveredMacModTremoloClock.hpp"

namespace reloaded::dsp::mod::mac {
// OWN storage; no native ABI or public/cold-state identity. The sibling is
// the second E-bank's callback projection, not the other Native audio channel.
// Audio remains the selected primary/first-wave profile.
struct MacModTremoloWaveBank {
    MacModWaveModeParameters first,second;
    ModCosineWaveState secondWave;
    ModSlewState morph,previous;
    std::uint32_t pendingShapeA=0,pendingShapeB=0,pendingSlewMode=0;
    std::uint8_t pendingInvertA=0,pendingInvertB=0,dirty=0;
    float rawWaveControl=0.f;
};
struct MacModTremoloMorphRuntime {
    MacModTremoloWaveBank primary;
    ModPrimaryVoiceState siblingVoice;
    MacModTremoloWaveBank sibling;
    float shapeBias=0.f,rawSmoothing=0.f,smoothing=0.f,halfControl6=0.f;
    bool prepared=false;
};
struct MacModTremoloMorphProviders {
    MacModWaveModeSine32 exp2=nullptr;
    MacModWaveModePower32 power=nullptr;
    void* context=nullptr;
};
// Source-ordered writes and expA,powA,expB,powB. A divides exponent/minimum
// by Fs; B multiplies by the rounded reciprocal. Only release/downTime and
// LOWBYTE-selected scale are read from old packets. Success also overwrites
// Fs,mode4,attack/upTime .1 and five coefficients; histories stay untouched.
// Late false may preserve a committed prefix. Distinct packets, conforming
// callbacks preserving configuration/FPCR; no flags/traps/errno guarantee.
bool prepareMacModMorphEnvelopesWithProviders(float sampleRate,ModSlewState& morph,
    ModSlewState& previous,MacModTremoloMorphProviders) noexcept;
bool prepareMacModMorphEnvelopes(float sampleRate,ModSlewState& morph,ModSlewState& previous) noexcept;
// Fresh OWN runtime after the existing fresh48k Core/clock preparation.
// Preserves the provided Core; false preserves runtime. Not a native warm
// lifecycle or a proof of preservation through opaque native constructors.
bool prepareMacModTremoloMorph48k(const ModTremoloCoreState&,MacModTremoloMorphRuntime&) noexcept;
// Slots4/5/7 model both banks' queued shape/split/smoothing. Slot6 retains
// ONLY the observed half-value store; its parent consumer is unqualified.
// Zero smoothing ignores Fs/config/provider. No queue is committed here.
bool setMacModTremoloMorphParameterWithPower(unsigned slot,float value,ModTremoloCoreState&,
    MacModTremoloMorphRuntime&,MacModWaveModePower32,void* context) noexcept;
bool setMacModTremoloMorphParameter(unsigned slot,float value,ModTremoloCoreState&,
    MacModTremoloMorphRuntime&) noexcept;
// Existing phase/level graph, first wave -> primary slew -> morph/previous
// advances -> deferred queue commit. Output uses the pre-advance envelope
// values; only the low invert bytes are committed. False may retain prefix.
bool advanceMacModPrimaryVoiceWithMorph(ModPrimaryVoiceState&,MacModTremoloWaveBank&) noexcept;
bool processMacModTremoloMorphClockedBlock32(float*,ModTremoloCoreState&,
    MacModTremoloClockRuntime&,MacModTremoloMorphRuntime&,const ModSourceClock*) noexcept;
}
