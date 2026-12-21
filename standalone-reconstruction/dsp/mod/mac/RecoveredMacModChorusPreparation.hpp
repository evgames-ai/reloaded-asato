#pragma once
#include "RecoveredMacModChorusAudio.hpp"
#include <type_traits>

namespace reloaded::dsp::mod::mac {
// Logical OWN storage only. No native layout, hidden payload, pointers or ABI.
// Existing member defaults are never used as the cold policy: the initializer
// explicitly zeros every candidate byte before installing the declared seed.
struct MacModChorusVoiceState {
    MacModChorusAudioState audio;
    MacModClockState clock;
    MacModClockTimeline timeline;
    MacModChorusShape shape;
};
static_assert(std::is_trivially_copyable_v<MacModChorusVoiceState>
              &&std::is_standard_layout_v<MacModChorusVoiceState>);

// Four fixed descriptors: highpass(mode2), highShelf(mode7), input/output LP
// (mode1). Uses only the three declared Mac mathematical arms and the local
// Darwin __exp10f/tanf/sqrtf float profile. Fs must be finite and positive;
// nonfinite derived values or zero denominators reject without changing ANY
// audio byte. Success replaces only these four sections' numeric fields and
// resets their two histories, preserving section padding and all other bytes.
// No old numeric audio fields are interpreted; delaySampleRate stays unchanged.
bool prepareMacModChorusFilters(MacModChorusAudioState& audio,float sampleRate) noexcept;

// Exact declared final OWN cold scalar state at48000Hz. Initializes every OWN
// byte, including padding/ring, and prepares the four filters before one commit.
// Old caller contents are not read. Clock first uses the earlier numeric seed,
// then final freeHz1/syncHz2/literal increment; the existing seed is unchanged.
// Both gain targets remain0: this is silent and does not activate public audio.
bool seedMacModChorusVoiceCold(MacModChorusVoiceState&) noexcept;

// Caller supplies live exclusive storage; failure preserves its complete bytes.
// Strict IEEE/RN-even/gradual-underflow, no-fast-math, no implicit contraction.
// No explicit FP environment mutation; flags/traps/errno/library first-use are
// outside this numerical contract. Non-Darwin returns false without mutation,
// with no PE/pow fallback. No public/default/session/native fidelity admission.
} // namespace reloaded::dsp::mod::mac
