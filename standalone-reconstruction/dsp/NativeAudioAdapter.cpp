#include "NativeAudioAdapter.hpp"
#include "NativeMacFpScope.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "amps/mac/RecoveredMacResampling.hpp"
#endif
#include <algorithm>
#include <cmath>

namespace reloaded::dsp {
namespace {
bool resamplingProfileSupported(NativeResamplingProfile profile) noexcept {
    if(profile==NativeResamplingProfile::windowsPe)return true;
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==NativeResamplingProfile::macArm64)return true;
#endif
    return false;
}
std::size_t resample(const float* input,std::size_t count,float* output,
                     amps::ResamplingState& state,NativeResamplingProfile profile) noexcept {
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==NativeResamplingProfile::macArm64) {
        const NativeMacFpScope fp;
        return amps::mac::processMacResampling(input,count,output,state);
    }
#endif
    return amps::processAmpResampling(input,count,output,state);
}
}
bool NativeAudioAdapter::prepare(float hostRate,const NativeSignalParameters& p,bool onlyAnalysis) noexcept {
    return prepareForMode(hostRate,p,onlyAnalysis?Mode::analysis:Mode::playback);
}

bool NativeAudioAdapter::prepareForTuner(float hostRate,const NativeSignalParameters& p) noexcept {
    return prepareForMode(hostRate,p,Mode::tunerOnly);
}

bool NativeAudioAdapter::prepareForMode(float hostRate,const NativeSignalParameters& p,Mode nextMode) noexcept {
    mode=nextMode;
    parameters=p;parametersPending=false;pathValid=true;graphRejected=false;nonFinite=graphRejections=0;
    internalCount=readIndex=writeIndex=queued=0;
    for(auto& channel:internal)channel.fill(0.f);
    for(auto& channel:outputQueue)channel.fill(0.f);
    rateValid=resamplingProfileSupported(p.resamplingProfile)&&std::isfinite(hostRate)
        &&hostRate>=32000.f&&hostRate<=192000.f&&std::floor(hostRate)==hostRate;
    if(rateValid)for(unsigned channel=0;channel<2;++channel) {
        rateValid=amps::prepareAmpResampling(static_cast<std::uint32_t>(hostRate),amps::ResamplingDirection::toInternal48k,toInternal[channel])&&rateValid;
        rateValid=amps::prepareAmpResampling(static_cast<std::uint32_t>(hostRate),amps::ResamplingDirection::fromInternal48k,fromInternal[channel])&&rateValid;
    }
    // Exactly the wrapper565000 preload; Farrow filtering is active at48k too.
    preload=rateValid?std::max<std::size_t>(32,static_cast<std::size_t>(std::ceil(double(hostRate)*32.0/48000.0))):32;
    queued=writeIndex=preload;
    if(mode==Mode::tunerOnly) {
        // Preparing a muted tuner must not warm the playback graph before the
        // first explicit preview. Some native stages retain state on prepare.
        path.prepareTunerAnalysis(parameters.tuner);
        return rateValid;
    }
    path.prepare(48000.f,parameters);
    pathValid=path.gainProfileSupported()&&path.gateProfileSupported()&&path.compressorProfileSupported()
        &&path.drivesProfileSupported()&&path.transposeProfileSupported()&&path.tapeProcessingProfileSupported()
        &&path.reverbProcessingProfileSupported();
    rateValid=rateValid&&pathValid;
    return rateValid;
}

void NativeAudioAdapter::setParameters(const NativeSignalParameters& p) noexcept {
    if(mode!=Mode::tunerOnly&&path.transposeRequiresExplicitPrepare()) {
        // A rejected Transpose epoch stays latched, including resampling-policy changes.
        // Store only a pending snapshot; explicit prepare is the sole recovery.
        parameters=p;parametersPending=true;return;
    }
    // This is an adapter policy change, not a plugin parameter event. Restart
    // our FIFO/resamplers at a declared prepare boundary when it is requested.
    if(rateValid&&p.resamplingProfile!=parameters.resamplingProfile) {
        const float hostRate=float(amps::ampResamplingModel(toInternal[0]).inputRate);
        prepareForMode(hostRate,p,mode);return;
    }
    parameters=p;parametersPending=true;
}

void NativeAudioAdapter::processInternalBlock() noexcept {
    if(parametersPending) {
        if(mode==Mode::tunerOnly)
            path.setTunerAnalysisControls(parameters.tuner);
        else
            path.setParameters(parameters);
        parametersPending=false;
    }
    if(mode!=Mode::playback) {
        if(mode==Mode::tunerOnly)
            path.analyseStereoBlock32(internal[0].data(),internal[1].data(),parameters.monoInput);
        else
            path.analyseStereoBlock32(internal[0].data(),internal[1].data());
        internalCount=0;return;
    }
    pathValid=path.processStereoBlock32(internal[0].data(),internal[1].data());
    if(!pathValid) {
        // Own host rejection policy: discard this quantum without advancing
        // From48k or appending it to the FIFO. Queued older audio is blocked
        // too, including the host sample that first observes the rejection.
        graphRejected=true;++graphRejections;
        for(auto& channel:internal)channel.fill(0.f);
        internalCount=0;return;
    }
    bool poisoned=false;
    for(auto& channel:internal)for(auto& sample:channel)if(!std::isfinite(sample)) {
        sample=0.f;++nonFinite;poisoned=true;
    }
    if(poisoned)path.recoverFromNonFinite();
    std::array<std::array<float,128>,2> host {};
    const auto count=resample(internal[0].data(),32,host[0].data(),fromInternal[0],parameters.resamplingProfile);
    resample(internal[1].data(),32,host[1].data(),fromInternal[1],parameters.resamplingProfile);
    // With the seven recovered rate pairs, at most128 outputs are generated
    // per inner block and the preload bounds queue occupancy below256 frames.
    for(std::size_t i=0;i<count;++i) {
        for(unsigned channel=0;channel<2;++channel) {
            const float value=host[channel][i];
            outputQueue[channel][writeIndex]=std::isfinite(value)?value:0.f;
            if(!std::isfinite(value))++nonFinite;
        }
        writeIndex=(writeIndex+1)%outputQueue[0].size();++queued;
    }
    internalCount=0;
}

void NativeAudioAdapter::processStereoSample(float left,float right,float& outLeft,float& outRight) noexcept {
    outLeft=outRight=0.f;
    if(!rateValid||graphRejected)return;
    // Generate current input's available output BEFORE the FIFO read, as
    // wrapper565790 does. At fractional rates a block can complete on the
    // exact frame the previous output is exhausted; reversing the order
    // would insert a spurious zero and shift every subsequent host sample.
    float resampled[2][2];
    const auto count=resample(&left,1,resampled[0],toInternal[0],parameters.resamplingProfile);
    resample(&right,1,resampled[1],toInternal[1],parameters.resamplingProfile);
    for(std::size_t i=0;i<count;++i) {
        internal[0][internalCount]=resampled[0][i];internal[1][internalCount]=resampled[1][i];
        if(++internalCount==32) {
            processInternalBlock();
            // To48k can generate two values for this host sample. Stop before
            // accepting its second value or consuming any existing FIFO audio.
            if(graphRejected)return;
        }
    }
    if(mode==Mode::playback&&queued) {
        outLeft=outputQueue[0][readIndex];outRight=outputQueue[1][readIndex];
        readIndex=(readIndex+1)%outputQueue[0].size();--queued;
    }
}

void NativeAudioAdapter::processStereo(const float* left,const float* right,float* outLeft,float* outRight,std::size_t frames) noexcept {
    for(std::size_t i=0;i<frames;++i) {
        // Read the pair before writing, permitting paired in-place host audio.
        const float l=left[i],r=right[i];
        processStereoSample(l,r,outLeft[i],outRight[i]);
    }
}
}
