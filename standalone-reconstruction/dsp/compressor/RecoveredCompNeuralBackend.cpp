#include "RecoveredCompNeuralBackend.hpp"
#include "../NativeMacFpScope.hpp"
#include "RecoveredCompFilters.hpp"
#include "../RecoveredFilterCoefficients.hpp"
#include "mac/RecoveredMacCompBiquad.hpp"
#include "mac/RecoveredMacCompTone.hpp"
#include "mac/RecoveredMacCompToneRate.hpp"
#include "../amps/mac/RecoveredMacMonoGain.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "../mac_room_prepare_v1/Filter.hpp"
#endif
#include <array>
#include <cstring>
#include <limits>
#include <cmath>
#include <math.h>

namespace reloaded::dsp::compressor {
namespace {
bool reject(CompNeuralBackendContext& c) noexcept {c.supported=false;return false;}
#if defined(__APPLE__) && defined(__aarch64__)
bool gainStorage(const float* samples,const GainState& state) noexcept {
    if(!samples)return false;
    const auto audio=reinterpret_cast<std::uintptr_t>(samples);
    const auto gain=reinterpret_cast<std::uintptr_t>(&state);
    constexpr auto bytes=32u*sizeof(float);
    constexpr auto limit=std::numeric_limits<std::uintptr_t>::max();
    if(audio%alignof(float)||gain%alignof(GainState)
       ||audio>limit-bytes||gain>limit-sizeof(GainState))return false;
    return audio+bytes<=gain||gain+sizeof(GainState)<=audio;
}
bool finiteGain(const GainState& state) noexcept {
    return std::isfinite(state.current)&&std::isfinite(state.target)
        &&std::isfinite(state.remainingSamples);
}
bool hostTanhf(void*,float input,float& output) noexcept {
    // Ordinary current-host libSystem call; no assertion of host=VM identity.
    output=::tanhf(input);return std::isfinite(output);
}
bool macPreparationDomain(const CompNeuralBackendContext& c) noexcept {
    return c.sampleRate==48000.f&&c.model&&c.activation.evaluate&&mac::supportsCurrentFpEnvironment();
}
bool refreshMac(float compression,CompState& state,CompNeuralBackendContext& c) noexcept {
    const auto& model=*c.model;
    const NativeMacFpScope fp;
    return mac::conditionFeatures(compression,{model.hyperWeights,model.hyperBias},
               state.features,state.hyperScratch,c.activation)
        &&mac::projectConditionTargets(state.features,
               {model.scaleMatrix,model.offsetMatrix,model.scaleBias,model.offsetBias},state.condition);
}
#endif
}
bool beginCompNeuralPrepare(CompNeuralProfile profile,float rate,CompNeuralBackendContext& c) noexcept {
    c={};c.profile=profile;c.sampleRate=rate;
    if(profile==CompNeuralProfile::windowsPe){c.supported=true;return true;}
    if(profile!=CompNeuralProfile::experimentalMacNeural)return false;
#if defined(__APPLE__) && defined(__aarch64__)
    if(rate!=48000.f||!mac::supportsCurrentFpEnvironment())return false;
    c.model=&compModelData();c.activation={hostTanhf,nullptr};
    c.supported=true;return true;
#else
    return false;
#endif
}
bool prepareCompToneRateWithBackend(float rate,Tone32State& state,CompNeuralBackendContext& c) noexcept {
    if(!c.supported||c.prepared)return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe)return true;
    if(c.profile!=CompNeuralProfile::experimentalMacNeural)return reject(c);
#if defined(__APPLE__) && defined(__aarch64__)
    if(!macPreparationDomain(c)||rate!=c.sampleRate)return reject(c);
    // These bytes were supplied by current OWN prepareTone, not acquired as
    // native physical defaults. Copy to real floats, then pass them by value.
    std::array<float,4> physical;
    static_assert(sizeof(physical)==sizeof(state.opaquePrefix));
    std::memcpy(physical.data(),state.opaquePrefix.data(),sizeof(physical));
    mac::ToneRateTerms next;
    if(!mac::computeToneRateTerms(rate,
           {physical[0],physical[1],physical[2],physical[3]},next))return reject(c);
    state.circuitTerms[3]=next.t3;state.circuitTerms[4]=next.t4;
    state.circuitTerms[5]=next.t5;state.circuitTerms[6]=next.t6;
    return true;
#else
    return reject(c);
#endif
}
bool prepareCompNeuralWithBackend(float compression,CompState& state,CompNeuralBackendContext& c) noexcept {
    if(!c.supported||c.prepared)return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        prepareComp(compression,state);
    } else if(c.profile==CompNeuralProfile::experimentalMacNeural) {
#if defined(__APPLE__) && defined(__aarch64__)
        if(!macPreparationDomain(c)||!std::isfinite(compression))return reject(c);
        // Explicit PE/OWN reset policy retained. No Source cold SNAP is claimed.
        state=CompState{};state.recurrent.hidden=c.model->initialHidden;
        if(!refreshMac(compression,state,c))return reject(c);
#else
        return reject(c);
#endif
    } else return reject(c);
    c.preparedProfile=c.profile;c.prepared=true;return true;
}
bool compNeuralBackendSupported(const CompNeuralBackendContext& c) noexcept {
    if(!c.prepared||!c.supported||c.profile!=c.preparedProfile)return false;
    if(c.profile==CompNeuralProfile::windowsPe)return true;
    if(c.profile!=CompNeuralProfile::experimentalMacNeural)return false;
#if defined(__APPLE__) && defined(__aarch64__)
    return macPreparationDomain(c);
#else
    return false;
#endif
}
bool updateMacCompFilterCoefficients(RecoveredFilterType type,float sampleRate,float frequency,
                                    float quality,float amplitude,Biquad32State& state,
                                    CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c)||c.profile!=CompNeuralProfile::experimentalMacNeural)return reject(c);
#if defined(__APPLE__) && defined(__aarch64__)
    namespace filter=::reloaded::dsp::experimental::mac_room_prepare_v1;
    filter::FilterSection next{};
    next.sampleRate=sampleRate;
    const auto math=filter::systemFilterMath();
    const auto mode=static_cast<std::uint32_t>(type);
    if(filter::calculateSection(next,mode,frequency,quality,amplitude,1.f,
                                filter::selectedDispatch,math)!=filter::FilterResult::updated)return reject(c);
    state.b0=next.coefficients[0];state.b1=next.coefficients[1];state.b2=next.coefficients[2];
    state.a1=next.coefficients[3];state.a2=next.coefficients[4];
    return true;
#else
    return reject(c);
#endif
}
bool updateCompConditionWithBackend(float compression,CompState& state,CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c))return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        updateCompCondition(compression,compModelData(),state);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    if(!std::isfinite(compression)||!refreshMac(compression,state,c))return reject(c);
    return true;
#else
    return reject(c);
#endif
}
bool processCompNeuralWithBackend(const float* input,float* output,CompState& state,CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c))return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        processCompNeuralBlock32(input,output,state);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    const NativeMacFpScope fp;
    if(!mac::processNetworkBlock32(input,output,c.model->network,state.condition,state.recurrent))return reject(c);
    return true;
#else
    return reject(c);
#endif
}
bool processCompBiquadWithBackend(float* samples,Biquad32State& state,CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c))return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        processCompBiquadBlock32(samples,state);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    // Unlike the three neural leaves, V11 called these filters outside FZ.
    // Preserve the effective outer FPCR: only the recurrence changes here.
    if(!mac::processBiquadBlock32(samples,state))return reject(c);
    return true;
#else
    return reject(c);
#endif
}
bool processCompToneWithBackend(const float* input,float* output,Tone32State& state,CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c))return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        processCompToneBlock32(input,output,state);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    // Like V12's four Biquads, inherit the outer caller FPCR unchanged.
    if(!mac::processToneBlock32(input,output,state))return reject(c);
    return true;
#else
    return reject(c);
#endif
}
bool processCompGainWithBackend(float* samples,GainState& state,CompNeuralBackendContext& c) noexcept {
    if(!compNeuralBackendSupported(c))return reject(c);
    if(c.profile==CompNeuralProfile::windowsPe) {
        processGainBlock32(samples,state);return true;
    }
#if defined(__APPLE__) && defined(__aarch64__)
    // OWN per-call failure policy. Copy the incoming triple, not a fresh seed.
    // Context and live audio/state ownership are exclusive caller premises.
    if(!gainStorage(samples,state)||!finiteGain(state))return reject(c);
    std::array<float,32> work;
    for(unsigned i=0;i<32;++i) {
        if(!std::isfinite(samples[i]))return reject(c);
        work[i]=samples[i];
    }
    auto next=state;
    // Exactly one existing Mac call; inherits FPCR, no new FZ scope/provider.
    amps::mac::processMonoGainBlock32(work.data(),next);
    if(!finiteGain(next))return reject(c);
    for(float value:work)if(!std::isfinite(value))return reject(c);
    // Endpoint checks do not prove arbitrary hidden intermediates finite.
    // The existing finite-intermediate numerical domain is still required.
    std::memcpy(samples,work.data(),sizeof(work));
    state.current=next.current;state.remainingSamples=next.remainingSamples;
    return true;
#else
    return reject(c);
#endif
}
} // namespace reloaded::dsp::compressor
