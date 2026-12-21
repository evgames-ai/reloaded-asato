#include "RecoveredTapeProcessing.hpp"
#include "RecoveredTapeCore.hpp"
#include "RecoveredTapeDelay.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/RecoveredMacTapeProcessing.hpp"
#include "../../amps/mac/RecoveredMacStereoGain.hpp"
#include "mac/RecoveredMacTapeSaturationAdapter.hpp"
#include "mac/RecoveredMacTapeWowFlutter.hpp"
#endif
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <limits>

namespace reloaded::dsp::timefx::tape {
namespace {
bool experimental(TapeProcessingContext& context) noexcept {
    if(!validateTapeProcessing(context))return false;
    if(context.profile==TapeProcessingProfile::experimentalMacPrimitives)return true;
    // An internal Mac adapter cannot silently execute the PE implementation.
    rejectTapeProcessing(context);return false;
}
bool fail(TapeProcessingContext& context) noexcept {rejectTapeProcessing(context);return false;}
#if defined(__APPLE__) && defined(__aarch64__)
// CF322 1670e1c..1671070: one shared coefficient sequence for L/R.
// Semantic fields only; no native ABI cast, producer/reset or new rejection.
// Finite, disjoint/exclusive audio/state and inherited FPCR0/FZ1 are premises
// for the numeric qualification; the existing OWN non-finite policy remains.
void macStereoSourceGain32(float* left,float* right,SourceGain20& source) noexcept {
    GainState gain{source.current,source.target,source.remaining};
    amps::mac::processStereoGainBlock32(left,right,gain);
    source.current=gain.current;source.remaining=gain.remainingSamples;
}
bool fpEnvironment() noexcept {
    std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value)::"memory");
    return value==0||value==(std::uint64_t{1}<<24);
}
bool downmix(float* out,const float* left,const float* right,TapeProcessingContext& context) noexcept {
    return mac::downmixBlock32({out,32},{left,32},{right,32})?true:fail(context);
}
#endif
}

bool prepareTapeProcessing(TapeProcessingProfile profile,float rate,TapeProcessingContext& context) noexcept {
    context={profile,false,true};
    if(profile==TapeProcessingProfile::windowsPe){context={profile,true,false};return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==TapeProcessingProfile::experimentalMacPrimitives&&std::isfinite(rate)&&rate==48000.f&&fpEnvironment()){
        context={profile,true,false};return true;
    }
#else
    (void)rate;
#endif
    return false;
}
bool tapeProcessingSupported(const TapeProcessingContext& context) noexcept {
    if(!context.valid||context.requiresPrepare)return false;
    if(context.profile==TapeProcessingProfile::windowsPe)return true;
#if defined(__APPLE__) && defined(__aarch64__)
    if(context.profile==TapeProcessingProfile::experimentalMacPrimitives)return true;
#endif
    return false;
}
void rejectTapeProcessing(TapeProcessingContext& context) noexcept {
    // Used only by this new processing/profile layer, never by !delayValid.
    context.valid=false;context.requiresPrepare=true;
}
bool validateTapeProcessing(TapeProcessingContext& context) noexcept {
    if(!tapeProcessingSupported(context))return fail(context);
#if defined(__APPLE__) && defined(__aarch64__)
    if(context.profile==TapeProcessingProfile::experimentalMacPrimitives&&!fpEnvironment())return fail(context);
#endif
    return true;
}
bool requestTapeProcessingProfile(TapeProcessingProfile requested,TapeProcessingContext& context) noexcept {
    if(requested!=context.profile)return fail(context);
    return tapeProcessingSupported(context);
}


bool processTapeMacWowFlutterBlock32(float* audio,TapeWowFlutterState& source,
                                     TapeProcessingContext& context) noexcept {
    if(!experimental(context))return false;
#if defined(__APPLE__) && defined(__aarch64__)
    namespace wf=mac::wowflutter;
    // Live/exclusive typed objects and context disjointness are caller premises.
    // Address checks prove neither foreign allocation capacity nor object lifetime.
    const auto separate=[](const void* a,std::size_t aBytes,
                           const void* b,std::size_t bBytes) noexcept {
        const auto x=reinterpret_cast<std::uintptr_t>(a);
        const auto y=reinterpret_cast<std::uintptr_t>(b);
        const auto maximum=std::numeric_limits<std::uintptr_t>::max();
        return aBytes<=maximum-x&&bBytes<=maximum-y&&(x+aBytes<=y||y+bBytes<=x);
    };
    const auto& wow=recoveredWowTable();
    const auto& flutter=recoveredFlutterTable();
    if(!audio||reinterpret_cast<std::uintptr_t>(audio)%alignof(float)!=0
       ||!separate(audio,32*sizeof(float),&source,sizeof(source))
       ||!separate(audio,32*sizeof(float),wow.data(),sizeof(wow))
       ||!separate(audio,32*sizeof(float),flutter.data(),sizeof(flutter)))
        return fail(context);
    if(source.ring!=source.ringStorage.data()||source.ringSize==0
       ||source.ringSize>source.ringStorage.size()||source.writeIndex>=source.ringSize)
        return fail(context);
    const auto& model=source.model;
    if(model.flutterTableIndex>static_cast<std::uint32_t>(std::numeric_limits<std::int32_t>::max()))
        return fail(context);
    const auto table=[&](const float* pointer) noexcept -> wf::ReadSpan {
        // Exact known starts only; unknown/interior wow remains an empty,
        // NONREJECTING descriptor until the leaf actually encounters an event.
        if(pointer==wow.data())return {wow.data(),wow.size()};
        if(pointer==flutter.data())return {flutter.data(),flutter.size()};
        return {nullptr,0};
    };
    const auto bits=[](float& to,const float& from) noexcept {std::memcpy(&to,&from,sizeof(float));};
    wf::Inputs input{};
    input.wowTable=table(model.wowTable);
    input.flutterTable=table(model.flutterTable);
    input.initialRing={source.ringStorage.data(),source.ringStorage.size()};
    for(unsigned i=0;i<32;++i)bits(input.audio[i],audio[i]);
    bits(input.state.wow.phase,model.wowPhase);
    input.state.wow.tableIndex=model.wowTableIndex;
    input.state.wow.pointIndex=model.wowPointIndex;
    for(unsigned i=0;i<4;++i)bits(input.state.wow.points[i],model.wowPoints[i]);
    for(unsigned f=0;f<3;++f){
        bits(input.state.wow.histories[f].z1,model.filters[f].history[0]);
        bits(input.state.wow.histories[f].z2,model.filters[f].history[1]);
        for(unsigned k=0;k<5;++k)bits(input.parameters.coefficients[f][k],model.filters[f].coefficients[k]);
    }
    bits(input.state.flutter.phase,model.flutterPhase);
    input.state.flutter.tableIndex=static_cast<std::int32_t>(model.flutterTableIndex);
    bits(input.parameters.wowLevel,model.wowLevel);
    bits(input.parameters.wowGain,model.wowGain);
    bits(input.parameters.sharedIncrement,model.phaseIncrement);
    bits(input.parameters.flutterDepth,model.flutterDepth);
    input.wowLength=model.wowTableSize;
    input.flutterLength=model.flutterTableSize;
    input.ringSize=source.ringSize;
    input.writeIndex=source.writeIndex;
    wf::Result result{};
    if(!wf::process32(input,result))return fail(context);
    // Validate every destination BEFORE the first non-failing publication.
    // Do not inspect dormant wow descriptors or impose blanket finite checks.
    if(result.writeIndex>=source.ringSize||result.state.flutter.tableIndex<0)return fail(context);
    for(const auto& write:result.writes)
        if(write.index>=source.ringSize||write.index>=source.ringStorage.size())return fail(context);
    for(const auto& write:result.writes)bits(source.ringStorage[write.index],write.value);
    auto& destination=source.model;
    bits(destination.wowPhase,result.state.wow.phase);
    destination.wowTableIndex=result.state.wow.tableIndex;
    destination.wowPointIndex=result.state.wow.pointIndex;
    for(unsigned i=0;i<4;++i)bits(destination.wowPoints[i],result.state.wow.points[i]);
    for(unsigned f=0;f<3;++f){
        bits(destination.filters[f].history[0],result.state.wow.histories[f].z1);
        bits(destination.filters[f].history[1],result.state.wow.histories[f].z2);
    }
    bits(destination.flutterPhase,result.state.flutter.phase);
    destination.flutterTableIndex=static_cast<std::uint32_t>(result.state.flutter.tableIndex);
    for(unsigned i=0;i<32;++i)bits(audio[i],result.audio[i]);
    source.writeIndex=result.writeIndex;
    return true;
#else
    (void)audio;(void)source;return fail(context);
#endif
}

bool processTapeMacGateBlock32(float* audio,TapeGateState& source,TapeProcessingContext& context) noexcept {
    if(!experimental(context))return false;
#if defined(__APPLE__) && defined(__aarch64__)
    const mac::GateCoefficients parameters{source.fastCoefficient,source.slowCoefficient,
        source.openingCoefficient,source.closingCoefficient,source.thresholdPower};
    mac::GateHistory history{source.fastPower,source.slowPower,source.envelope};
    if(!mac::gateBlock32({audio,32},{audio,32},{&parameters,&history}))return fail(context);
    source.fastPower=history.fastPower;source.slowPower=history.slowPower;source.envelope=history.envelope;
    return true;
#else
    (void)audio;(void)source;return fail(context);
#endif
}
bool processTapeMacCoreBandBlock32(float* audio,TapeSourceBand& band,TapeProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(!experimental(context))return false;
#if defined(__APPLE__) && defined(__aarch64__)
    auto& filter=band.filter;const auto& c=filter.coefficients;
    const mac::BiquadCoefficients coefficients{c[0],c[1],c[2],c[3],c[4]};
    mac::BiquadHistory history{filter.history[0],filter.history[1]};
    if(!mac::biquadBlock32({audio,32},{&coefficients,&history}))return fail(context);
    filter.history[0]=history.z1;filter.history[1]=history.z2; //Other OWN history words stay intact.
    // Separate PE/OWN scale remains before the selected checked gain.
    for(unsigned i=0;i<32;++i)audio[i]=filter.scale*audio[i];
    return mac::binding::processSourceGain32(audio,band.gain,context);
#else
    (void)audio;(void)band;return fail(context);
#endif
}
bool processTapeMacStereoBandBlock32(float* left,float* right,TapeStereoBand& band,
                                      TapeProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(!experimental(context))return false;
#if defined(__APPLE__) && defined(__aarch64__)
    // Typed OWN callers supply live/exclusive audio32, band and context. Keep
    // the observed channel stages ordered; do not eagerly validate the R fields.
    for(unsigned channel=0;channel<2;++channel){
        float* audio=channel==0?left:right;
        auto& filter=band.filters[channel];const auto& c=filter.coefficients;
        const mac::BiquadCoefficients coefficients{c[0],c[1],c[2],c[3],c[4]};
        mac::BiquadHistory history{filter.history[0],filter.history[1]};
        if(!mac::biquadBlock32({audio,32},{&coefficients,&history}))return fail(context);
        filter.history[0]=history.z1;filter.history[1]=history.z2;
        // Separate scale remains OWN, with no new validation or normalization.
        for(unsigned i=0;i<32;++i)audio[i]=filter.scale*audio[i];
    }
    // One shared Mac gain advance after both successful channel filters/scales.
    // True does not certify scale/gain finitude, native producers or cold state.
    macStereoSourceGain32(left,right,band.gain);return true;
#else
    (void)left;(void)right;(void)band;return fail(context);
#endif
}
bool readTapeMacHeadBlock32(float* audio,TapeFractionalReader& source,TapeProcessingContext& context) noexcept {
    if(!experimental(context))return false;
#if defined(__APPLE__) && defined(__aarch64__)
    if(!source.ring||source.ring->size<=0)return fail(context);
    const mac::ReaderParameters parameters{source.targetMilliseconds,source.sampleRate,
        source.upCoefficient,source.downCoefficient};
    mac::ReaderHistory history{source.currentMilliseconds,source.lastMilliseconds};
    const mac::RingReadView ring{source.ring->samples,static_cast<std::size_t>(source.ring->size),source.ring->writeIndex};
    if(!mac::readerBlock32({audio,32},{&parameters,&history,ring}))return fail(context);
    source.currentMilliseconds=history.currentMilliseconds;source.lastMilliseconds=history.lastMilliseconds;
    return true;
#else
    (void)audio;(void)source;return fail(context);
#endif
}

bool processTapeCoreBlock32(float* left,float* right,TapeCoreState& s,TapeSaturationArena& arena,
                            TapeProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(!validateTapeProcessing(context))return false;
    if(context.profile==TapeProcessingProfile::windowsPe){processTapeCoreBlock32(left,right,s,arena);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    // Prepared OWN shell remains the contract for the unported stages. Guard
    // the primary ring before the existing write loop; this is not a Source
    // owner/layout validation or a new allocation/prepare policy.
    if(!s.ring.samples||s.ring.size<=0||s.ring.writeIndex<0||s.ring.writeIndex>=s.ring.size)return fail(context);
    std::array<float,32> mono;
    if(!downmix(mono.data(),left,right,context))return false;
    if(!mac::binding::processSourceGain32(s.feedback.data(),s.feedbackGain,context))return false;
    for(unsigned j=0;j<32;++j)mono[j]=mono[j]+s.feedback[j];
    if(!processTapeMacGateBlock32(mono.data(),s.gate,context))return false;
    if(!processTapeMacWowFlutterBlock32(mono.data(),s.modulation,context))return false;
    if(!processTapeMacSaturationBlock32(mono.data(),s.saturation,arena,context))return false;
    if(!processTapeMacCoreBandBlock32(mono.data(),s.filters.bands[1],context)
       ||!processTapeMacCoreBandBlock32(mono.data(),s.filters.bands[0],context))return false;
    for(unsigned j=0;j<32;++j){s.ring.samples[s.ring.writeIndex]=mono[j];++s.ring.writeIndex;if(s.ring.writeIndex>=s.ring.size)s.ring.writeIndex-=s.ring.size;}
    std::fill_n(left,32,0.f);std::fill_n(right,32,0.f);
    for(unsigned head=0;head<4;++head){
        std::array<float,32> l,r;
        if(!s.readers[head]||!readTapeMacHeadBlock32(l.data(),*s.readers[head],context))return fail(context);
        if(head==3)s.feedback=l;
        r=l;
        if(!mac::binding::processSourceGain32(l.data(),s.heads[head].left,context))return false;
        if(!mac::binding::processSourceGain32(r.data(),s.heads[head].right,context))return false;
        for(unsigned j=0;j<32;++j){left[j]=l[j]+left[j];right[j]=r[j]+right[j];}
    }
    return true;
#else
    (void)left;(void)right;(void)s;(void)arena;return fail(context);
#endif
}
bool processTapeDelayBlock32(float* left,float* right,TapeDelayState& s,TapeSaturationArena& arena,
                             TapeProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(!validateTapeProcessing(context))return false;
    if(context.profile==TapeProcessingProfile::windowsPe){processTapeDelayBlock32(left,right,s,arena);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    std::array<float,32> originalL,originalR,delayedL,delayedR;
    std::copy_n(left,32,originalL.begin());std::copy_n(right,32,originalR.begin());
    macStereoSourceGain32(left,right,s.input);
    std::copy_n(left,32,delayedL.begin());std::copy_n(right,32,delayedR.begin());
    for(unsigned j=0;j<32;++j){const auto write=s.latencyIndex,read=(write-static_cast<std::uint32_t>(s.latency))&127u;
        s.latencyRings[2][write]=originalL[j];s.latencyRings[3][write]=originalR[j];
        s.latencyRings[0][write]=delayedL[j];s.latencyRings[1][write]=delayedR[j];
        originalL[j]=s.latencyRings[2][read];originalR[j]=s.latencyRings[3][read];
        delayedL[j]=s.latencyRings[0][read];delayedR[j]=s.latencyRings[1][read];
        s.latencyIndex=(write+1u)&127u;
    }
    if(!downmix(left,left,right,context))return false;
    if(!processTapeMacCoreBandBlock32(left,s.inputFilters.bands[1],context)
       ||!processTapeMacCoreBandBlock32(left,s.inputFilters.bands[0],context))return false;
    std::copy_n(left,32,right);
    if(!processTapeCoreBlock32(left,right,s.core,arena,context))return false;
    for(unsigned j=3;j>0;--j)
        if(!processTapeMacStereoBandBlock32(left,right,s.tone[j-1],context))return false;
    macStereoSourceGain32(left,right,s.driveCompensation);
    macStereoSourceGain32(left,right,s.polarity);
    macStereoSourceGain32(originalL.data(),originalR.data(),s.bypassDry);
    macStereoSourceGain32(delayedL.data(),delayedR.data(),s.delayedDry);
    macStereoSourceGain32(left,right,s.wet);
    for(unsigned j=0;j<32;++j){left[j]=delayedL[j]+left[j];right[j]=delayedR[j]+right[j];}
    for(unsigned j=0;j<32;++j){left[j]=originalL[j]+left[j];right[j]=originalR[j]+right[j];}
    return true;
#else
    (void)left;(void)right;(void)s;(void)arena;return fail(context);
#endif
}
} // namespace reloaded::dsp::timefx::tape
