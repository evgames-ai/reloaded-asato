#pragma once
#include "RecoveredCompModel.hpp"
#include "../RecoveredGain.hpp"
#include "mac/RecoveredMacCompNumerics.hpp"
#include <cstdint>

namespace reloaded::dsp {
enum class RecoveredFilterType : std::uint32_t;
}

namespace reloaded::dsp::compressor {

enum class CompNeuralProfile : std::uint8_t {windowsPe,experimentalMacNeural};
struct Biquad32State;
struct Tone32State;

// Separate OWN backend owner. No fields are added to CompState/NetworkState,
// CompWetState or CompMonoState. Lifetime/exclusive use are the caller's duty.
// model is an immutable OWN compModelData() view, never a Source pointer.
struct CompNeuralBackendContext {
    CompNeuralProfile profile=CompNeuralProfile::windowsPe;
    CompNeuralProfile preparedProfile=CompNeuralProfile::windowsPe;
    float sampleRate=0.f;
    bool prepared=false,supported=false;
    const CompModelData* model=nullptr;
    mac::ConditionerActivationProvider activation{};
};

// Explicit preparation is the only recovery/profile-selection operation.
// PE preserves its existing numerics/rate/environment behavior. Mac requires
// AppleARM64, rate exactly48000 and caller FPCR0 or01000000. The three neural
// leaves alone run with FZ set and restore the caller, including failure.
// The same explicit Mac profile also chooses four arithmetic-only Biquad
// leaves. Those inherit the outer FPCR unchanged; no new FZ scope is added.
// Tone dirty-coefficient/audio arithmetic also inherits that outer FPCR.
// Gain processing also inherits that FPCR, using supplied semantic triples.
// Tone terms3..6 use the supplied OWN physical words during explicit Mac
// prepare only. Four conditional post-audio +1 gain rearms also select the
// existing Mac target helper. The highpass prepare and both shelf coefficient
// deliveries reuse the shared Mac filter graph. Cold/default policy, timing,
// other circuit
// preparation, scales and automation retain their existing PE/OWN policy.
// No native timing/default identity is implied.
bool beginCompNeuralPrepare(CompNeuralProfile,float sampleRate,CompNeuralBackendContext&) noexcept;
// Called only between successful beginCompNeuralPrepare and neural prepare.
// PE is an unchanged no-op. Mac reads the four physical floats already stored
// by OWN prepareTone via memcpy (not a Source-layout cast), computes explicit
// rate terms and commits circuitTerms3..6 only. No cache/history/dirty/reset,
// model/provider, FPCR or physical/default selection. False latches supported
// and preserves every Tone byte; no fallback or whole-prepare rollback.
bool prepareCompToneRateWithBackend(float sampleRate,Tone32State&,CompNeuralBackendContext&) noexcept;
bool prepareCompNeuralWithBackend(float compression,CompState&,CompNeuralBackendContext&) noexcept;
bool updateCompConditionWithBackend(float compression,CompState&,CompNeuralBackendContext&) noexcept;
bool processCompNeuralWithBackend(const float* input,float* output,CompState&,CompNeuralBackendContext&) noexcept;
// Checked dispatch at the four wet Biquad positions only. PE calls its
// original leaf; Mac failure latches context false with no fallback/rollback.
// Inherits FPCR0/FZ1 exactly as at the corresponding V11 outer call.
bool processCompBiquadWithBackend(float*,Biquad32State&,CompNeuralBackendContext&) noexcept;
// Supplied OWN Tone terms/history; no prepare/reset/carrier work.
// PE delegates unchanged; Mac false latches this existing context.
bool processCompToneWithBackend(const float*,float*,Tone32State&,CompNeuralBackendContext&) noexcept;
// Supplied GainState view, never a Source-layout cast. Only these processing
// calls change: no target/timing/reset/carrier/provider operation. PE delegates
// unchanged. Mac validates storage/finite words, runs the existing mono leaf
// once on exact work copies, then publishes current/countdown/audio on success.
// Detected failure latches false and leaves this call's audio/triple unchanged;
// earlier graph calls are not rolled back. Valid live exclusive state/context
// and audio ownership, plus finite used intermediates, remain caller premises.
// No FPCR write, allocation, gain clamp or general FPSR/trap/NaN contract.
bool processCompGainWithBackend(float*,GainState&,CompNeuralBackendContext&) noexcept;
bool compNeuralBackendSupported(const CompNeuralBackendContext&) noexcept;
// Publish only b0/b1/b2/a1/a2 using the shared Mac filter calculation.
// Requires a prepared Mac context. Failure latches the context and leaves
// the destination coefficients intact.
bool updateMacCompFilterCoefficients(RecoveredFilterType,float sampleRate,float frequency,
                                    float quality,float amplitude,Biquad32State&,
                                    CompNeuralBackendContext&) noexcept;

// Mac adapter chooses the4561-word linked OWN model and host tanhf explicitly.
// Static CF model/import joins do not prove host=VM provider behavior, native
// cold prepare/snap, live owner identity, or a complete Mac compressor.
// Mac failures latch supported=false; no fallback. No allocation or rollback.
} // namespace reloaded::dsp::compressor
