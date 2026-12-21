#pragma once
#include "RecoveredRoomFDN.hpp"

namespace reloaded::dsp::cab {
struct RoomFDNParameters {
    float sampleRate=48000.f,decaySeconds=5.f;
    float lowFrequency=80.f,lowDecayDecibels=-12.f;
    float highFrequency=4500.f,highDecayDecibels=-36.f;
    float modulationRate=.25f,modulationDepth=2.5f;
};
// Fresh native initialization of62c610's literal tables and smoother defaults.
// Clears previously unused memory as a native ownership policy.
void initializeRoomFDN(RoomFDNState&) noexcept;
// Port62c7f0 +62ee50 +62e370 +62e790 +62e080, without parent Room controls.
// Prepared state and normalized controls are a separate contract. Finite
// Fs8..96k, decay.1..20s, freq0<Nyquist, attenuation-60..0, rate0..10,
// modulation0..5ms. Not a claim for every combination before oracle completion.
bool prepareRoomFDN(RoomFDNState&,const RoomFDNParameters&) noexcept;
} // namespace reloaded::dsp::cab
