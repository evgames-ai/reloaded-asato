#pragma once
#include "RecoveredDrive1981.hpp"
#include "RecoveredProtein.hpp"
#include "../RecoveredGain.hpp"
#include <cstdint>
namespace reloaded::dsp::drives {
enum class DriveNeuralProfile:std::uint8_t{windowsPe,experimentalMacNeural};
struct DriveActivationProvider{bool(*evaluate)(void*,float,float&)noexcept=nullptr;void* context=nullptr;};
// Model/provider are explicit immutable live bindings. Seed is an explicit
// OWN/legacy initial-state policy from caller, NOT a Source/Mac cold proof.
// Its values are sampled by begin before owner reset, including owner-aliasing
// seed input. Later snapshots do not reread it; only explicit prepare does.
struct Drive1981NeuralBindings{const Drive1981Weights* model=nullptr;DriveActivationProvider activation{};const RecurrentState* initialSeed=nullptr;};
struct ProteinNeuralBindings{const ProteinWeights* model=nullptr;DriveActivationProvider activation{};const RecurrentState* initialSeed=nullptr;};
template<class Binding,unsigned Features>struct DriveNeuralContext {
 DriveNeuralProfile profile=DriveNeuralProfile::windowsPe,preparedProfile=DriveNeuralProfile::windowsPe,begunProfile=DriveNeuralProfile::windowsPe;
 float sampleRate=0.f,begunSampleRate=0.f;bool begun=false,prepared=false,supported=false;
 Binding bindings{},preparedBindings{},begunBindings{};
 RecurrentState seedSnapshot{}; // copied before any surrounding PE/OWN reset
 std::array<float,Features> features{};
 std::array<float,Features*2> hyperScratch{};
 std::array<float,64> networkScratch{};
};
using Drive1981NeuralContext=DriveNeuralContext<Drive1981NeuralBindings,16>;
using ProteinNeuralContext=DriveNeuralContext<ProteinNeuralBindings,32>;
bool sameDriveNeuralBindings(const Drive1981NeuralBindings&,const Drive1981NeuralBindings&)noexcept;
bool sameDriveNeuralBindings(const ProteinNeuralBindings&,const ProteinNeuralBindings&)noexcept;
bool beginDrive1981NeuralPrepare(DriveNeuralProfile,float,const Drive1981NeuralBindings&,Drive1981NeuralContext&)noexcept;
bool beginProteinNeuralPrepare(DriveNeuralProfile,float,const ProteinNeuralBindings&,ProteinNeuralContext&)noexcept;
// PE marks the already-legacy-prepared state, without modifying it. Mac copies
// caller seed snapshot then updates targets only. No Lead reset/.5/warmup.
bool prepareDrive1981Neural(const std::array<float,2>&,RecurrentState&,Drive1981NeuralContext&)noexcept;
bool prepareProteinNeural(const std::array<float,2>&,RecurrentState&,ProteinNeuralContext&)noexcept;
bool driveNeuralSupported(const Drive1981NeuralContext&)noexcept;
bool driveNeuralSupported(const ProteinNeuralContext&)noexcept;
bool updateDrive1981Neural(const std::array<float,2>&,RecurrentState&,Drive1981NeuralContext&)noexcept;
bool updateProteinNeural(const std::array<float,2>&,RecurrentState&,ProteinNeuralContext&)noexcept;
bool processDrive1981Neural(float* samples32,RecurrentState&,Drive1981NeuralContext&)noexcept;
bool processProteinNeural(float* samples32,RecurrentState&,ProteinNeuralContext&)noexcept;
// Checked dispatch for ONLY the two wet magnitude/polarity audio stages in
// each Drive. PE delegates unchanged. Mac uses the existing MonoGain leaf on
// per-call work copies, inheriting outer FPCR after the neural scope. False
// preserves this gain's entry audio/triple and rejects supported/prepared;
// prior neural/ring/first-gain state is not rolled back. Target, timing,
// setters/prepare/cold/scales/other gains remain unchanged. Caller supplies
// live exclusive disjoint32-float audio/state/context and finite used
// intermediates; endpoint guards do not extend the leaf's numeric domain.
bool processDriveWetGainBlock32(float*,GainState&,Drive1981NeuralContext&)noexcept;
bool processDriveWetGainBlock32(float*,GainState&,ProteinNeuralContext&)noexcept;
// Generic compatibility contract for the nine reviewed dry/post/mix owners.
// This explicitly extends the OWN supplied-GainState scope; the historical
// wet entry signatures, implementation and four wet call sites stay unchanged.
// Each typed alias delegates once to the same context admission/work-copy gate.
// Inherit its finite-used-intermediate/ownership premises and FPCR0/FZ1; keep
// the existing per-call commit/reject policy, PE behavior and prepare recovery.
inline bool processDriveGainBlock32(float* samples,GainState& gain,Drive1981NeuralContext& context)noexcept{
 return processDriveWetGainBlock32(samples,gain,context);
}
inline bool processDriveGainBlock32(float* samples,GainState& gain,ProteinNeuralContext& context)noexcept{
 return processDriveWetGainBlock32(samples,gain,context);
}
// Mac is AppleARM64/rate48000/caller FPCR0 or01000000 only. Only the neural
// leaves use NativeMacFpScope(FZ1) and restore caller on failure. Contexts and
// scratch are separate from PE state layouts. Failures latch false, no fallback;
// only begin+explicit owner prepare can recover. Other external policy remains PE/OWN.
// All tensors/state/input and used intermediates finite; immutable bindings,
// independent context/state/model/audio, conforming noalloc provider required.
// Later failure may retain earlier state/scratch/audio writes: no rollback.
} // namespace reloaded::dsp::drives
