#pragma once
#include "RecoveredGainMonoCore.hpp"
#include "ExperimentalMacGraphGain.hpp"
#include "ExperimentalMacGateOwner.hpp"
#include "amps/RecoveredD30Mono.hpp"
#include "amps/RecoveredStar.hpp"
#include "amps/RecoveredLeadMono.hpp"
#include "amps/RecoveredAmpCombo.hpp"
#include "amps/RecoveredAutomatedAmpCombo.hpp"
#include "eq/RecoveredStereoEq.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "eq/mac/RecoveredMacStereoEq.hpp"
#include "amps/mac/RecoveredPreparedD30StarAmpPairControl.hpp"
#include "amps/mac/RecoveredPreparedMacAmpPairControl.hpp"
#endif
#include "cab/RecoveredStockCab.hpp"
#include "cab/RecoveredCabRoom.hpp"
#include "cab/RecoveredCustomCab.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "ExperimentalMacStockCab.hpp"
#include "ExperimentalMacCabModelProjection.hpp"
#endif
#include "drives/RecoveredDrive1981Mono.hpp"
#include "drives/RecoveredProteinMono.hpp"
#include "timefx/tape/RecoveredTapeDelay.hpp"
#include "timefx/late/RecoveredReverb.hpp"
#include "compressor/RecoveredCompMono.hpp"
#include "gate/RecoveredInputGate.hpp"
#include "mod/RecoveredModMono.hpp"
#include "mod/RecoveredModClock.hpp"
#include "mod/mac/RecoveredMacModChorusLifecycle.hpp"
#include "mod/mac/RecoveredMacModTremoloClock.hpp"
#include "mod/mac/RecoveredMacModTremoloMorph.hpp"
#include "transpose/RecoveredTranspose.hpp"
#include "doubler/RecoveredDoubler.hpp"
#include "doubler/RecoveredDoublerGraphMute.hpp"
#include "tuner/RecoveredTuner.hpp"
#include "metronome/RecoveredMetronome.hpp"
#include <array>
#include <cstdint>
#include <memory>
#include <type_traits>

namespace reloaded::dsp {

// Fixed storage crosses the message/audio boundary by value. Revision changes
// request an IR reload; no file, reference counting or reclamation runs in DSP.
struct NativeCustomIR {
    cab::CustomIRPayload payload;
    std::uint64_t revision=0;
};

// Kernel choice for EQ only; other stages keep their own arithmetic profiles.
enum class NativeGainProfile : std::uint8_t { windowsPe,experimentalMacGraph };
enum class NativeGateProfile : std::uint8_t { windowsPe,experimentalMacGraph };
enum class NativeCabinetProfile : std::uint8_t { windowsPe,experimentalMacStock,experimentalMacStockModel };
enum class NativeEqProfile : std::uint8_t { windowsPe,macArm64 };
enum class NativeResamplingProfile : std::uint8_t { windowsPe,macArm64 };
// Mac C/Chorus, six output/transition gains, Tremolo shape0/inner targets/VCA.
// Mac phase/level/free-rate and supplied-coefficient slew math are selected.
// Transport-backed Tremolo lifecycle is selected separately below.
enum class NativeModulationProfile : std::uint8_t { windowsPe,macArm64 };
// The audio owner copies the current meter inputs without advancing either
// oscillator. Chorus/Vibrato retain their phase and shape. The active Tremolo
// model provides its primary voice before intensity is applied to the audio.
struct NativeModulationMeterSnapshot {
    float phase=0.f;
    mod::mac::MacModChorusShape shape{};
    float tremoloLevel=0.f;
    std::uint32_t currentModel=0,requestedModel=0,available=0;
};
static_assert(std::is_trivially_copyable_v<NativeModulationMeterSnapshot>);
// Explicit OWN arithmetic profiles. macArm64 uses all three prepared Mac amps;
// the earlier mixed profile remains available for regression/review. Neither
// selection alone qualifies Source constructor/host/runtime or full-chain GO.
enum class NativeAmpProfile : std::uint8_t { windowsPe,macD30StarLeadPe,macArm64 };

// Device-free state passed from the application at a 32-frame boundary.
// These are NATIVE control values, after the recovered public mappings.
// The application transports snapshots; kernels retain their own smoothers.
struct NativeSignalParameters {
    NativeGainProfile gainProfile=NativeGainProfile::windowsPe;
    NativeGateProfile gateProfile=NativeGateProfile::windowsPe;
    float inputDecibels=0.0f,outputDecibels=0.0f;
    bool pedalsEnabled=true,ampEnabled=true,postEffectsEnabled=true;
    tuner::TunerControls tuner;
    metronome::MetronomeControls metronome;
    double metronomeBpm=120.;
    // Local standalone transport policy, separate from source trigger mute.
    bool metronomeTransportPlaying=false;
    bool gateEnabled=true,monoInput=false;
    float gateThresholdNormalized=1.f/6.f;
    int transposeSemitones=0;
    // Mac processing +24 local-init filter words; fresh/reset/ratio/outer remain PE/OWN.
    transpose::TransposeProcessingProfile transposeProfile=transpose::TransposeProcessingProfile::windowsPe;
    std::array<transpose::mac::CosineProvider,2> transposeCosineProviders{};
    bool doublerActive=false;
    doubler::DoublerSettings doubler{true,6.f,-8.940696716308594e-7f,1.299999117851257f};
    std::int32_t selectedAmp=1;
    NativeAmpProfile amplifierProfile=NativeAmpProfile::windowsPe;
    amps::D30Controls d30;
    amps::StarControls star;
    amps::LeadControls lead;
    compressor::CompMonoControls compressor{.5f,.5f,.5f,.5f,1.f};
    ::reloaded::dsp::compressor::CompNeuralProfile compressorProfile=
        ::reloaded::dsp::compressor::CompNeuralProfile::windowsPe;
    mod::ModMonoControls modulation{.5f,.5f,0.f,0.f,1.f};
    // Opt into the source cold model-selection order. This does not select a
    // new Tremolo/Chorus arithmetic profile or claim a warm source prepare.
    bool sourceInitialModulation=false;
    NativeModulationProfile modulationProfile=NativeModulationProfile::windowsPe;
    // The standalone Mac binding opts into the primary clock/context owner.
    // Explicit supplied-Core clients retain their existing free lifecycle.
    bool macTremoloClock=false;
    // Selected primary waveform/slew transitions; sibling audio/private6 consumer remain unqualified.
    bool macTremoloMorph=false;
    float modulationSync=0.f,modulationNote=6.f; // Native public2/3; used with this owner.
    float d30OutputDecibels=0.0f,starOutputDecibels=0.0f;
    float leadOutputDecibels=0.0f;
    drives::Drive1981Parameters drive1981 {0.5f,0.5f,0.5f,true};
    drives::ProteinParameters protein {0.5f,0.5f,0.5f,0.0f,true};
    // Explicit experimental neural bindings. Default PE never selects Mac
    // data/provider/seed; caller owns all pointee lifetimes. Seed is OWN/legacy.
    drives::DriveNeuralProfile drive1981Profile=drives::DriveNeuralProfile::windowsPe;
    drives::DriveNeuralProfile proteinProfile=drives::DriveNeuralProfile::windowsPe;
    std::array<drives::Drive1981NeuralBindings,2> drive1981NeuralBindings{};
    std::array<drives::ProteinNeuralBindings,2> proteinNeuralBindings{};
    NativeCabinetProfile cabinetProfile=NativeCabinetProfile::windowsPe;
    bool cabinetEnabled=true;
    cab::StockCabParameters cabinet;
    std::array<cab::RoomSendParameters,2> cabinetRoom;
    std::array<NativeCustomIR,6> customImpulses;
    eq::StereoEqParameters equalizer;
    NativeEqProfile equalizerProfile=NativeEqProfile::windowsPe;
    NativeResamplingProfile resamplingProfile=NativeResamplingProfile::windowsPe;
    timefx::tape::TapeProcessingProfile tapeProcessingProfile=timefx::tape::TapeProcessingProfile::windowsPe;
    timefx::tape::TapeDelaySettings tapeDelay;
    timefx::late::ReverbProcessingProfile reverbProcessingProfile=timefx::late::ReverbProcessingProfile::windowsPe;
    timefx::late::ReverbSettings reverb;
    // App-only capability reporting. This does not enter any DSP equation.
    std::uint32_t missingActiveStages=0;
};
static_assert(std::is_trivially_copyable_v<NativeSignalParameters>,"Audio snapshots must own fixed POD storage");

// Native application composition around the individually recovered cores.
// Order Comp->Protein->1981->Mod->Amp->Cab->GEQ->Delay->Reverb comes from
// the shipped Workbench graphs. The current integration enables recovered
// Gate->Transpose->InputGain->Comp->Protein->1981->Mod->Amp->Cab/Room->EQ->Doubler->Tape->Reverb->OutputGain.
// Unavailable modules are reported by the application, not substituted with
// generic effects. Host buffering/routing is our macOS adapter, not PE ABI.
class NativeSignalPath {
public:
    NativeSignalPath() noexcept;
    void prepare(float innerSampleRate,const NativeSignalParameters&) noexcept;
    void setParameters(const NativeSignalParameters&) noexcept;
    // Explicit native boundary recovery. Normal prepare retains the source
    // Doubler's random/history state; invalid output requires fresh numeric
    // ownership in the same preallocated memory instead.
    void recoverFromNonFinite() noexcept;
    bool processStereoBlock32(float* left,float* right) noexcept;
    // Audio-owner entry for an already published32-frame Mod transport snapshot.
    // Both Mod instances consume the same immutable frame. Finite BPM/seconds
    // and representable tick arithmetic are required by the recovered clock.
    bool processStereoBlock32(float* left,float* right,const mod::ModSourceClock&) noexcept;
    // Own standalone policy for the NEXT internal block: running audio seconds,
    // local metronome BPM/position, resync on prepare or local transport start.
    const mod::ModSourceClock& modulationTransportContext() const noexcept {return modulationContext;}
    // Analysis-only host mode uses the same input detector without advancing
    // amps, effect tails or the output resamplers. No sound is returned.
    void prepareTunerAnalysis(const tuner::TunerControls&) noexcept;
    void setTunerAnalysisControls(const tuner::TunerControls&) noexcept;
    void analyseStereoBlock32(const float* left,const float* right,bool monoInput) noexcept;
    void analyseStereoBlock32(const float* left,const float* right) noexcept {
        analyseStereoBlock32(left,right,controls.monoInput);
    }
    const tuner::TunerSnapshot& tunerSnapshot() const noexcept {return tuner::tunerSnapshot(tuners[0]);}
    bool tunerHasPublished() const noexcept {return tunerPublished[0];}
    // Call only on the owning audio thread; publish this value to the UI.
    NativeModulationMeterSnapshot modulationMeterSnapshot() const noexcept;
    int metronomeCurrentStep() const noexcept {return controls.metronomeTransportPlaying?metronome::metronomeCurrentStep(metronomeState):-1;}
    const NativeSignalParameters& parameters() const noexcept {return controls;}
    float sampleRate() const noexcept {return rate;}
    bool gainProfileSupported() const noexcept {return experimentalGainsValid;}
    bool gateProfileSupported() const noexcept {return experimentalGatesValid;}
    bool compressorProfileSupported() const noexcept {return compressorsValid;}
    // Prepared-epoch validity, like the compressor getter; process still
    // rechecks context/domain and latches failures at the audio boundary.
    bool drivesProfileSupported() const noexcept {return drivesNeuralValid;}
    bool transposeProfileSupported() const noexcept {return transposeValid&&!transposeProcessingLatched;}
    // Pending snapshots never clear a rejected partial Mac processing epoch.
    bool transposeRequiresExplicitPrepare() const noexcept {return transposeProcessingLatched;}
    // Prepared processing capability only; legacy delay settings validity stays
    // separate so PE snapshot/resampling recovery is not globally latched.
    bool tapeProcessingProfileSupported()const noexcept {return tapeDelay->processingProfile()==controls.tapeProcessingProfile&&tapeDelay->processingProfileSupported();}
    bool tapeRequiresExplicitPrepare()const noexcept {return tapeDelay->processingRequiresExplicitPrepare();}
    bool reverbProcessingProfileSupported()const noexcept {return reverb->processingProfile()==controls.reverbProcessingProfile&&reverb->processingProfileSupported();}
    bool reverbRequiresExplicitPrepare()const noexcept {return reverb->processingRequiresExplicitPrepare();}

private:
    friend struct NativeMacTransposeIntegrationTestAccess;
    friend struct NativeMacTapeIntegrationTestAccess;
    friend struct NativeMacReverbIntegrationTestAccess;
    friend struct NativeExperimentalGainTestAccess;
    friend struct NativeExperimentalGateTestAccess;
    friend struct NativeModulationContextTestAccess;
    friend struct NativeModulationMeterTestAccess;
    friend struct NativeMacEqIntegrationTestAccess;
    friend struct NativeMacAmpIntegrationTestAccess;
    friend struct NativeThreeMacAmpIntegrationTestAccess;
    friend struct NativeMacCompIntegrationTestAccess;
    float rate=48000.0f;
    NativeSignalParameters controls;
    std::array<GainMonoCore,2> inputGain,outputGain;
#if defined(__APPLE__) && defined(__aarch64__)
    // Separate lazy OWN Mac epoch; PE construction does not seed it.
    experimental::MacGraphGains experimentalGains;
    experimental::MacGraphGates experimentalGates;
#endif
    bool experimentalGainsValid=true,experimentalGainRateValid=true;
    bool experimentalGatesValid=true,experimentalGateRateValid=true;
    bool processGate(unsigned channel,float* audio,const float* detector) noexcept;
    std::array<gate::InputGateState,2> inputGate;
    std::array<tuner::TunerState,2> tuners;
    std::array<bool,2> tunerPublished{{false,false}};
    void processTuner(unsigned channel,float* samples) noexcept;
    metronome::MetronomeState metronomeState;
    metronome::MetronomeClockState metronomeTransport;
    metronome::MetronomeSourceClock metronomeClock;
    bool metronomeValid=true;
    std::unique_ptr<std::array<transpose::TransposeState,2>> pitch=std::make_unique<std::array<transpose::TransposeState,2>>();
    bool transposeValid=false,transposeProcessingLatched=false;
    std::array<transpose::TransposeProcessingContext,2> transposeProcessing;
    void invalidateTransposeProcessingEpoch() noexcept;
    bool processTranspose(unsigned channel,float* audio) noexcept;
    std::array<compressor::CompMonoState,2> compressors;
    std::array<compressor::CompNeuralBackendContext,2> compressorBackends;
    bool compressorsValid=true;
    std::array<mod::ModMonoState,2> modulation;
    bool modulationValid=true;
    std::array<mod::ModClockState,2> modulationClocks;
    std::array<mod::mac::MacModChorusRuntimeState,2> modulationMac;
    std::array<mod::mac::MacModTremoloClockRuntime,2> modulationTremoloClocks;
    std::array<mod::mac::MacModTremoloMorphRuntime,2> modulationTremoloMorphs;
    std::array<float,2> modulationLevelValues{{1.f,1.f}};
    mod::ModSourceClock modulationContext;
    std::array<amps::AutomatedAmpComboState,2> amplifiers;
    bool amplifiersValid=true;
#if defined(__APPLE__) && defined(__aarch64__)
    // Allocate once, before audio. Native prepare reconstructs these numeric
    // owners, just as the legacy Native amp policy does. No Source warm reset
    // is inferred. Internal Lead configuration is applied at prepare only.
    struct MacAmplifierStorage {
        amps::mac::PreparedD30StarAmpStatePair states;
        amps::mac::PreparedD30StarAmpStereoWork work;
        amps::mac::PreparedD30StarAmpLeadPair lead;
        amps::mac::PreparedD30StarAmpPairControlCache cache;
        MacAmplifierStorage() noexcept;
    };
    std::unique_ptr<MacAmplifierStorage> macAmplifiers=std::make_unique<MacAmplifierStorage>();
    bool prepareMacAmplifiers(const NativeSignalParameters&) noexcept;
    // Separate,preallocated full Mac state. No PE Lead slices or duplicate
    // Master/public owners. Native prepare uses the declared fresh OWN policy;
    // physical snapshots use the paired cache without implicit prepare/ticks.
    struct CompleteMacAmplifierStorage {
        amps::mac::PreparedMacAmpStatePair states;
        amps::mac::PreparedMacAmpStereoWork work;
        amps::mac::PreparedMacAmpPairControlCache cache;
        CompleteMacAmplifierStorage() noexcept;
    };
    std::unique_ptr<CompleteMacAmplifierStorage> completeMacAmplifiers=std::make_unique<CompleteMacAmplifierStorage>();
    bool prepareCompleteMacAmplifiers(const NativeSignalParameters&) noexcept;
#endif
    std::array<drives::Drive1981MonoState,2> drive1981;
    std::array<drives::ProteinMonoState,2> protein;
    std::array<drives::Drive1981NeuralContext,2> drive1981Backends;
    std::array<drives::ProteinNeuralContext,2> proteinBackends;
    bool drivesNeuralValid=true;
    std::unique_ptr<cab::CustomCabState> cabinet=std::make_unique<cab::CustomCabState>();
    bool cabinetValid=false;
#if defined(__APPLE__) && defined(__aarch64__)
    // Construct immutable assets/owners before audio; snapshots do not allocate.
    bool updateMacCustomImpulses(const NativeSignalParameters& parameters,bool replaceAll) noexcept;
    std::unique_ptr<experimental::MacStockCabinet> macStockCabinet=
        std::make_unique<experimental::MacStockCabinet>();
    experimental::MacCabModelProjection macCabModelProjection;
#endif
    eq::StereoEqState equalizer;
#if defined(__APPLE__) && defined(__aarch64__)
    // Construct once. Source prepare preserves existing targets and histories;
    // invalid-state recovery explicitly reconstructs this separate owner.
    eq::mac::StereoEqSourceState macEqualizer;
#endif
    std::unique_ptr<doubler::RecoveredDoubler> doublerProcessor=std::make_unique<doubler::RecoveredDoubler>();
    doubler::DoublerGraphMuteState doublerMute,doublerDryMute;
    std::array<GainMonoCore,2> doublerDryGain;
    bool doublerValid=false;
    std::unique_ptr<timefx::tape::RecoveredTapeDelay> tapeDelay=std::make_unique<timefx::tape::RecoveredTapeDelay>();
    bool delayValid=false;
    std::unique_ptr<timefx::late::RecoveredReverb> reverb=std::make_unique<timefx::late::RecoveredReverb>();
    bool reverbValid=false;
};
}
