#pragma once
#include "RecoveredMacModChorusPreparation.hpp"

namespace reloaded::dsp::mod::mac {
struct MacModChorusMixState {
    std::uint32_t mode;
    float vibratoLevel,chorusWetLevel,chorusDryLevel;
};
struct MacModChorusRuntimeState {
    MacModChorusVoiceState voice;
    MacModChorusMixState mix;
    float rate,intensity;
    std::uint32_t algorithm;
};
static_assert(std::is_trivially_copyable_v<MacModChorusRuntimeState>);

// OWN fixed-capacity numerical lifecycle. Rebase the OLD timeline before
// changing Fs; recalculate filters and clear audio histories/ring. Preserve
// delaySampleRate (48000), ramps, gains, capacities and all cursors. Reset
// clock phase to the raw finite phaseOffset (without range clamp/wrap). The
// rounded new Fs*3600 scale must fit nonzero U32. Caller supplies coherent C clock/cache state,
// initialized exclusive storage; false preserves every byte.
bool prepareMacModChorusVoice(MacModChorusVoiceState&,float sampleRate) noexcept;
bool setMacModChorusMixMode(MacModChorusRuntimeState&,std::uint32_t mode) noexcept;
bool setMacModChorusLevel(MacModChorusRuntimeState&,std::uint32_t privateId,
                          float decibels) noexcept;

// Cold final scalar seed -> prepare -> free/note13 -> mix -> levels6/7/8.
// No gain snap, context step, audio, device or native constructor is invoked.
bool prepareMacModChorusSourceSelected(float sampleRate,float normalizedRate,
    float normalizedIntensity,float outputDb,std::uint32_t mixMode,
    MacModChorusRuntimeState&) noexcept;

// Only the scalar callbacks needed by the existing public wrapper. Sync/note
// remain outside that public API. No parameter smoothing is duplicated here.
bool setMacModChorusScalarParameter(MacModChorusRuntimeState&,
    std::uint32_t privateId,float value) noexcept;
bool processMacModChorusRuntimeBlock32(float* audio,MacModChorusRuntimeState&,
    const ModSourceClock*) noexcept;
} // namespace reloaded::dsp::mod::mac
