#pragma once
#include "RecoveredMacStarParameter.hpp"
#include "../../RecoveredGain.hpp"
#include <array>
#include <cstddef>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// OWN semantic storage, not the commercial Module/Impl ABI. Any implicit
// member initializers inherited from the leaf types are OWN values only.
// Callers initialize ALL bytes, including metadata/opaque, before these APIs.
struct MacGainTuple20 { GainTiming timing; GainState gain; };
struct MacGainOwnerState {
    std::array<StarParameter64,2> nodes; // magnitude dB, polarity
    MacGainTuple20 magnitude,polarity;
};
struct MacGainOwnerWork {
    MacGainOwnerState staged;
    std::array<float,32> left,right;
};
enum class MacGainPhysicalParameter { magnitudeDecibels,polarityValue };

static_assert(sizeof(GainTiming)==8&&sizeof(GainState)==12
              &&sizeof(MacGainTuple20)==20);
static_assert(offsetof(MacGainTuple20,timing)==0&&offsetof(MacGainTuple20,gain)==8);
static_assert(std::is_standard_layout_v<MacGainOwnerState>
              &&std::is_trivially_copyable_v<MacGainOwnerState>
              &&sizeof(MacGainOwnerState)==168&&alignof(MacGainOwnerState)==8);
static_assert(offsetof(MacGainOwnerState,nodes)==0
              &&offsetof(MacGainOwnerState,magnitude)==128
              &&offsetof(MacGainOwnerState,polarity)==148);
static_assert(std::is_standard_layout_v<MacGainOwnerWork>
              &&std::is_trivially_copyable_v<MacGainOwnerWork>
              &&sizeof(MacGainOwnerWork)==424&&alignof(MacGainOwnerWork)==8);
static_assert(offsetof(MacGainOwnerWork,staged)==0
              &&offsetof(MacGainOwnerWork,left)==168
              &&offsetof(MacGainOwnerWork,right)==296);

// Fresh OWN storage only: writes the90 operational bytes and preserves78B
// of caller metadata/reserved/ownerBytes. mode0/2, steps0, dirty1, all node
// scalars+0; tuples {48000,20/100,0,0,0}. Does not call/interpret ownerBytes.
// Not a constructor, default mapper, warm reset, prepare or source restore.
void seedMacGainOwnerOperationalFields(MacGainOwnerState&) noexcept;

// Explicit event with OWN physical domain dB[-96,96]/polarity[0,1], finite.
// No snap/clamp/default/normalization. Only chosen node profile mode0/2 and
// steps0 + primitive operational fields are checked. Other node/tuples unread.
bool setMacGainOwnerPhysicalTarget(MacGainOwnerState&,MacGainPhysicalParameter,
                                   float physical) noexcept;

// Narrow effect: reads ONLY explicit finite Fs>0, two node targets and two
// old linear targets, plus finite derivatives. Epsilon retains old target bits;
// selected->current, remaining+0, writes Fs, preserves ms and all128B nodes.
// Unread initialized poison is admitted/preserved. Not process-readiness.
bool snapMacGainOwnerFromExistingTargets(MacGainOwnerState&,float sampleRate) noexcept;

// Logical callbacks by design, never a stored pointer. Force emits both even
// dirty0, magnitude then polarity, preserves increment/steps/opaque. Profile
// mode0/2, steps0; finite target/current/increment guards are OWN extensions of
// the frozen primitive. Callback timing is read ONLY on a changed linear target.
bool forceMacGainOwnerNodes2(MacGainOwnerState&) noexcept;

// Staged SNAP -> FORCE only. Does not seed or deliver new physical events.
// Can reject primitive operational poison that the narrow snap alone accepts.
bool prepareMacGainOwnerNumerical(MacGainOwnerState&,float sampleRate) noexcept;

// One control tick for32 frames. Dirty0 skips before leaf bool interpretation;
// only dirty nodes need finite operational fields/callback inputs. No audio
// gain countdown advance. Current emissions are not descriptor-clamped.
bool advanceMacGainOwnerNodes32(MacGainOwnerState&) noexcept;

// Exactly32 finite samples/channel, in place. Live, fully initialized, exclusive
// State/Work/audio spans must be valid and mutually disjoint. Float4 alignment
// and overflow-safe spans are guarded before copies/dereferences; guards do not
// prove VM validity. Work explicit, disposable on false; Mono NEVER reads or
// writes Work.right. Stereo advances each common gain once, magnitude then pole.
// Tick + finite-state/ramp derivatives + each leaf's finite output are checked.
// False preserves all168B State and128/256B caller audio. Not inter-thread or
// wholegraph atomicity. No timing validation on duplicate callbacks; dirty0
// skips may retain unread operational poison, but gain states must be finite.
bool processMacGainOwnerMonoBlock32(float* samples32,MacGainOwnerState&,
                                    MacGainOwnerWork&) noexcept;
bool processMacGainOwnerStereoBlock32(float* left32,float* right32,
                                      MacGainOwnerState&,MacGainOwnerWork&) noexcept;

// Source-static + OWN composition of frozen Parameter/GainControls/MonoGain/
// StereoGain, with retained leaf qualifications separate. Inherits FPCR; no
// allocation, locks, clock, Original, callbacks by address or runtime selection.
// Float intermediate/domain checks may affect FPSR/errno; those effects/order
// are outside rollback. C++17, no-fast-math and contraction disabled required.
} // namespace reloaded::dsp::amps::mac
