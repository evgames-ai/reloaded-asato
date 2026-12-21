#pragma once
#include "NativeSignalPath.hpp"
#include "amps/RecoveredAmpResampling.hpp"
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp {
// Native host composition using the recovered To48k/From48k Farrow kernels.
// The original wrapper's preload and32-frame remainder policy are preserved;
// this class does not reproduce its Windows ABI or original host callbacks.
class NativeAudioAdapter {
public:
    bool prepare(float hostSampleRate,const NativeSignalParameters&,bool analysisOnly=false) noexcept;
    bool prepareForTuner(float hostSampleRate,const NativeSignalParameters&) noexcept;
    void setParameters(const NativeSignalParameters&) noexcept;
    void processStereoSample(float left,float right,float& outputLeft,float& outputRight) noexcept;
    void processStereo(const float* left,const float* right,float* outputLeft,float* outputRight,std::size_t frames) noexcept;
    bool supported() const noexcept {return rateValid&&pathValid;}
    std::size_t preloadFrames() const noexcept {return preload;}
    std::uint64_t nonFiniteSamples() const noexcept {return nonFinite;}
    // A false graph result latches silence until prepare; it is not NaN recovery.
    // Like nonFiniteSamples, this count starts again at each prepare boundary.
    std::uint64_t graphRejectedBlocks() const noexcept {return graphRejections;}
    const tuner::TunerSnapshot& tunerSnapshot() const noexcept {return path.tunerSnapshot();}
    bool tunerHasPublished() const noexcept {return path.tunerHasPublished();}
    NativeModulationMeterSnapshot modulationMeterSnapshot() const noexcept {return path.modulationMeterSnapshot();}
    int metronomeCurrentStep() const noexcept {return mode==Mode::playback?path.metronomeCurrentStep():-1;}
private:
    friend struct NativeMacTransposeIntegrationTestAccess;
    friend struct NativeMacTapeIntegrationTestAccess;
    friend struct NativeMacReverbIntegrationTestAccess;
    friend struct NativeExperimentalGainTestAccess;
    friend struct NativeExperimentalGateTestAccess;
    enum class Mode { playback, analysis, tunerOnly };
    bool prepareForMode(float hostSampleRate,const NativeSignalParameters&,Mode) noexcept;
    void processInternalBlock() noexcept;
    NativeSignalPath path;
    NativeSignalParameters parameters;
    std::array<amps::ResamplingState,2> toInternal,fromInternal;
    std::array<std::array<float,32>,2> internal {};
    std::array<std::array<float,512>,2> outputQueue {};
    std::size_t internalCount=0,readIndex=0,writeIndex=0,queued=0,preload=32;
    std::uint64_t nonFinite=0,graphRejections=0;
    bool rateValid=false,pathValid=true,graphRejected=false,parametersPending=false;
    Mode mode=Mode::playback;
};
}
