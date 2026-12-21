#pragma once
#include "RecoveredMacTapeNetwork.hpp"
#include "RecoveredMacTapeConditioner.hpp"
#include "../RecoveredTapeSaturation.hpp"
#include "../RecoveredTapeProcessing.hpp"

namespace reloaded::dsp::timefx::tape::mac::binding {
// Internal semantic OWN copies; no native arena ABI, casts or persistent cache.
// Live/exclusive objects are caller premises. Helpers copy bits, do not validate
// or consume the sixteen model pads, sixteen bank pads or ninety-six scratch
// cells. Finitude/FPCR policy belongs to the accepted numerical leaves.
NetworkModel gatherModel(const TapeSaturationArena&) noexcept;
NetworkState gatherState(const TapeSaturationArena&) noexcept;
void scatterState(const NetworkState&,TapeSaturationArena&) noexcept;

// Compile-time immutable lifetime. These are the48 accepted OWN literal
// identities, not a factory, model selection or a new default policy.
const ConditionerEndpoints& endpoints() noexcept;

// Reads the current arena on EVERY block. Input is by value; output and arena
// must be live/exclusive/disjoint. False preserves all output/arena bytes.
// True scatters only16 active A/B cells and publishes the32 output cells.
bool processArenaNetwork32(NetworkInputs32,Block32&,TapeSaturationArena&) noexcept;

// Internal supplied-state view for the thirteen selected core mono-gain owners.
// audio names exactly32 live floats, exclusive/disjoint from state/context.
// Reads only current/target/remaining, not sampleRate/milliseconds. Preserve
// target/Fs/ms bits; publish only current/remaining and audio after full success.
// Finitude checks cover used fields/inputs and published results, not every
// internal temporary: snap can accept an overflowing comparison difference of
// finite endpoints when its products/endpoint stay finite. FPSR is excluded.
// The Mac leaf inherits FPCR; no setter, timing producer or fallback is added.
// False latches the same context; this view preserves its state/audio on false.
bool processSourceGain32(float* audio,SourceGain20&,TapeProcessingContext&) noexcept;
}

namespace reloaded::dsp::timefx::tape {
// AppleARM64 partial-profile adapter. audio names32 live cells disjoint from
// state/arena/context. Existing dirty/load/startup, gains, separate scales and
// peak/coefficient selection keep their PE/OWN policy. Supplied drive/DC/filter/
// follower arithmetic and the wet/dry gains use their checked Mac leaves.
// Each leaf publishes locally only after true; false latches context and stops.
// Earlier shell/NN/DC/filter/gain/sum writes are NOT rolled back. dcFilter[2],
// prior follower.last and the unselected coefficient are not leaf inputs.
// Recovery is the existing declared prepare boundary; no new FP scope.
bool processTapeMacSaturationBlock32(float*,TapeSaturationState&,
                                   TapeSaturationArena&,TapeProcessingContext&) noexcept;
}
