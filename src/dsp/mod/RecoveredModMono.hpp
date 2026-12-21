#pragma once
#include "RecoveredModChorus.hpp"
#include "RecoveredModTremolo.hpp"
#include "../RecoveredRingDelay.hpp"
#include "../amps/RecoveredAmpParameter.hpp"

namespace reloaded::dsp::mod {
namespace mac { struct MacModChorusRuntimeState;struct MacModTremoloClockRuntime;struct MacModTremoloMorphRuntime; }
struct ModMonoControls {
    float rate=.5f,intensity=.5f,mode=0.f,outputDb=0.f,bypass=0.f;
};
// IDs are the actual public native parameter registry, not XML property IDs.
// Sync/note delivery requires the transport-backed Mac overload below.
enum class ModMonoParameter : std::uint32_t {bypass=0,rate=1,sync=2,note=3,intensity=4,mode=5,outputDb=6};
struct ModMonoState {
    ModMonoControls controls;
    ModTremoloCoreState tremolo;
    ModChorusState chorus;
    GainState output{1.f,1.f,0.f},polarity{1.f,1.f,0.f};
    GainTiming outputTiming{48000.f,20.f},polarityTiming{48000.f,100.f};
    std::array<GainState,2> modelFade{{{1.f,1.f,0.f},{0.f,0.f,0.f}}};
    GainTiming modelFadeTiming{48000.f,50.f};
    std::uint32_t currentModel=0,requestedModel=0,modelPending=0,alignmentPath=0;
    RingDelay128State modelAlignment;
    GainState processedFade{1.f,1.f,0.f},bypassFade{0.f,0.f,0.f};
    GainTiming bypassFadeTiming{48000.f,50.f};
    std::uint32_t currentBypass=0,requestedBypass=0,bypassPending=0;
    RingDelay128State bypassAlignment;
    std::array<amps::AmpParameterRamp,7> publicParameters;
    std::array<amps::AmpParameterRamp,12> tremoloParameters;
    std::array<amps::AmpParameterRamp,2> gainParameters;
    std::array<amps::AmpParameterRamp,9> chorusParameters;
};

// Actual607c00/6079b0 sequential fades. Repeated requests while pending first
// commit the previous request, matching the source; supply real events only.
void requestModMode(float nativeMode,ModMonoState&) noexcept;
void requestModBypass(float nativeBypass,ModMonoState&) noexcept;
// Mac target-only outer requests. No Mac C sidecar is read; the caller owns its
// mix delivery/seed. Unchanged target is success, rejected math returns false.
// Failure may follow a committed prefix; no whole-state rollback is promised.
bool requestModModeMac(float nativeMode,ModMonoState&) noexcept;
bool requestModBypassMac(float nativeBypass,ModMonoState&) noexcept;
// Queues native targets. The7→12→2→9 node scheduler runs at the next
// processModMonoBlock32, coalescing multiple host writes before that block.
void setModMonoParameter(ModMonoParameter,float value,ModMonoState&) noexcept;
void setModMonoControls(const ModMonoControls&,ModMonoState&) noexcept;
void advanceModMonoParameters(ModMonoState&) noexcept;
// Selected-control preparation, with inline storage and snapped outer fades.
// Native rate is0..1 and is mapped by a recovered five-point curve. The XML
// modSpeed property is physicalHz; its native remapping is a separate binding.
// Complete graph is48000Hz. This API covers the three public audio modes with
// free-running clock (native sync0), waveform0 and optional voices disabled.
void prepareModMono(float sampleRate,const ModMonoControls&,ModMonoState&) noexcept;
// Fresh OWN full-graph48k controls: explicit zero gain seed -> Mac dB/polarity
// -> snap. Preserves legacy prepare above; false preserves caller state.
bool prepareModMonoMac(float sampleRate,const ModMonoControls&,ModMonoState&) noexcept;
// Exact32-frame granularity, mono, in place. No allocation, device or host API.
void processModModelBlock32(float*,ModMonoState&) noexcept;
// Audio-only outer609050; useful when a separately audited scheduler owns
// delivery. The ordinary public process below advances parameters first.
void processModMonoAudioBlock32(float*,ModMonoState&) noexcept;
void processModMonoBlock32(float*,ModMonoState&) noexcept;
// Same selection/fades/parameter scheduling, with an external Chorus clock.
// Tremolo and bypass behavior remain the existing implementations. The clock
// advances only when the selected Chorus/Vibrato model is actually processed.
void processModModelClockedBlock32(float*,ModMonoState&,ModClockState&,const ModSourceClock*) noexcept;
void processModMonoAudioClockedBlock32(float*,ModMonoState&,ModClockState&,const ModSourceClock*) noexcept;
void processModMonoClockedBlock32(float*,ModMonoState&,ModClockState&,const ModSourceClock*) noexcept;
// Existing outer scheduler with prepared Mac C audio and six Mac gain renderers
// (Tremolo output/polarity, two model fades, processed/dry bypass fades).
// Target scheduling uses the Mac float order and local system dB conversion;
// Tremolo uses the checked Mac shape0 wave, inner targets and fused VCA.
// Scalar advance reuses its matching finite graph. Mac phase/voice-level and
// free-rate mapping and slew use the supplied finite Mac profile.
// Chorus consumes the shared context exactly once only when selected. Failure
// propagates to the caller; outer/earlier state is not globally rolled back.
// Finite32-sample input and initialized disjoint storage. Four fades require
// finite current/target in[0,1]; selected output/polarity allow finite signed
// gains above1. Any positive countdown must cover at least32 samples. Entry
// readiness rejects before parameter/audio mutation; later failures can follow
// committed parameters/stages. No FP-control changes or device/allocation APIs.
bool processModMonoMacClockedBlock32(float*,ModMonoState&,
    mac::MacModChorusRuntimeState&,const ModSourceClock*) noexcept;
// Per-channel E11 value projection kept outside the frozen legacy packet.
// The four-argument API above retains the same audio behavior without retaining
// this unused-by-VCA value. The projection must be disjoint from DSP storage.
bool processModMonoMacClockedBlock32(float*,ModMonoState&,
    mac::MacModChorusRuntimeState&,const ModSourceClock*,float& levelValue) noexcept;
// Transport-backed primary Tremolo owner. Public2/3 and private1/2 require
// this overload; the supplied-Core APIs above retain their free profile.
bool processModMonoMacClockedBlock32(float*,ModMonoState&,
    mac::MacModChorusRuntimeState&,const ModSourceClock*,float& levelValue,
    mac::MacModTremoloClockRuntime&) noexcept;
// Selected primary queued waveform/slew transitions and ordinary private4/5/7
// callbacks; slot6 is a retained value projection only. The separate sibling
// bank is not the other Native channel; its audio/clock remains unqualified.
// Existing4/5/6-argument routes retain their original behavior.
bool processModMonoMacClockedBlock32(float*,ModMonoState&,
    mac::MacModChorusRuntimeState&,const ModSourceClock*,float& levelValue,
    mac::MacModTremoloClockRuntime&,mac::MacModTremoloMorphRuntime&) noexcept;
}
