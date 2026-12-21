#pragma once
#include "RecoveredTransposeKernel.hpp"
#include "../RecoveredGain.hpp"
#include "../amps/RecoveredAmpParameter.hpp"
namespace reloaded::dsp::transpose {
// Module getter1421320a0 returns Impl+0x2c, explicitly cleared by prepare5ff160.
// This is declared graph latency, distinct from variable granular signal age.
inline constexpr std::uint32_t transposeDeclaredLatency48k=0;
// Native ownership of the recovered mono module's audio state. Keep on the
// heap when embedding in a large graph. Rebind kernel storage after any move.
struct TransposeState {
    TransposeKernelState kernel;
    GainState processedFade{0.f,0.f,0.f},dryFade{1.f,1.f,0.f};
    GainTiming transitionTiming{48000.f,50.f};
    std::uint32_t currentDry=1,requestedDry=1,transitionPending=0;
    std::uint32_t alignmentSamples=0,alignmentWrite=0;
    std::array<float,128> dryRing{};
    amps::AmpParameterRamp publicSemitones;
    std::array<amps::AmpParameterRamp,3> kernelParameters;
};
// Public XML intProperty: -12..12 semitones, graph fixed at48000Hz. Rejects
// invalid values without mutation. Fresh preparation snaps both outer fades.
bool prepareTranspose48k(TransposeState&,int semitones=0)noexcept;
// Queue one public property write. Coalesces writes before the next block in
// the same way as the recovered public->internal node scheduler.
bool setTransposeSemitones(TransposeState&,int semitones)noexcept;
void advanceTransposeParameters(TransposeState&)noexcept;
// Source5fe550 callback; also useful for a separately qualified scheduler.
// This is a parameter event, not a per-block polling setter.
void requestTransposeSemitones(TransposeState&,float semitones)noexcept;
// Exact32 writable mono floats, in place; no allocation. The public process
// advances parameter nodes, then runs the original14218a5d0+5fe7b0 path.
void processTransposeAudioBlock32(float*,TransposeState&)noexcept;
void processTransposeBlock32(float*,TransposeState&)noexcept;
} // namespace reloaded::dsp::transpose

// Private processing-only profile extension. The complete PE header prefix above
// remains unchanged. Fresh/reset/ratio/outer remain PE/OWN; the Mac profile
// selects only the mapped24 local-initialization filter words.
#include "RecoveredTransposeProcessingBackend.hpp"
namespace reloaded::dsp::transpose {
// Explicit prepare creates a new processing epoch. It calls the existing PE
// prepare/reset/ratio/coefficient path as OWN policy, without provider calls or
// additional warmup. Mac then selects the mapped20 coefficients+4 roots only;
// this is NOT a recovered full Mac preparation/cold contract.
// Mac requires AppleARM64/exact inherited FPCR0/FZ1 and explicit live provider.
// State, context and provider mutable storage are independent. No allocations.
bool prepareTranspose48k(TransposeState&,int semitones,TransposeProcessingProfile,
                         const mac::CosineProvider&,TransposeProcessingContext&) noexcept;
bool setTransposeSemitones(TransposeState&,int semitones,TransposeProcessingContext&) noexcept;
// Only the kernel processing is Mac. Old dryRing/fades/add/handoff are copied
// literally as PE/OWN wrapper policy. No PE kernel runs after the Mac leaf.
// Exactly32 live writable floats, disjoint from full state/context/provider
// mutable context. No provider inspection/mutation of these owners or FPCR.
// False latches context unsupported; partial state/audio may remain. Caller
// discards the quantum and can recover only via an explicit valid prepare.
bool processTransposeAudioBlock32(float*,TransposeState&,TransposeProcessingContext&) noexcept;
bool processTransposeBlock32(float*,TransposeState&,TransposeProcessingContext&) noexcept;
} // namespace reloaded::dsp::transpose
