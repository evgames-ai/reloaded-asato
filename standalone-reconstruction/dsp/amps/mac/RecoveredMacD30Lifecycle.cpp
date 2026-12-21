#include "RecoveredMacD30Lifecycle.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
std::uint32_t bits(float value) noexcept {
    std::uint32_t word;std::memcpy(&word,&value,4);return word;
}
bool finite(float value) noexcept {return (bits(value)&0x7f800000u)!=0x7f800000u;}
void storeBits(float& value,std::uint32_t word) noexcept {std::memcpy(&value,&word,4);}
struct Range {std::uintptr_t begin,end;};
bool range(const void* pointer,std::size_t bytes,Range& result) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(pointer);
    if(begin==0||begin>UINTPTR_MAX-bytes)return false;
    result={begin,begin+bytes};return true;
}
bool disjoint(const Range& a,const Range& b) noexcept {return a.end<=b.begin||b.end<=a.begin;}
template<class Values>bool finiteValues(const Values& values) noexcept {
    for(float value:values)if(!finite(value))return false;return true;
}
bool selectedTarget(float previous,float desired,std::uint32_t& selected) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float difference=previous-desired;
    if(!finite(difference))return false;
    constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
    selected=std::fabs(difference)>epsilon?bits(desired):bits(previous);
    return true;
}
} // namespace

bool applyD30NeuralPrepareEffect(const float* raw,const D30ModelData& model,
                                D30State& neural) noexcept {
    if(reinterpret_cast<std::uintptr_t>(raw)&3u)return false;
    Range controls,weights,state;
    if(!range(raw,16,controls)||!range(&model,sizeof(model),weights)||!range(&neural,sizeof(neural),state)
       ||!disjoint(controls,weights)||!disjoint(controls,state)||!disjoint(weights,state))return false;
    if(bits(model.network.outputBias)!=0u)return false;
    D30NativeControls current;
    std::memcpy(current.data(),raw,16);
    if(!finiteValues(current))return false;
    D30State staged;
    std::memcpy(&staged,&neural,sizeof(staged));
    staged.recurrent.hidden.fill(0.f);
    staged.condition.currentScale.fill(0.f);staged.condition.currentOffset.fill(0.f);
    if(!::reloaded::dsp::amps::mac::updateD30Condition(current,model,staged)
       ||!finiteValues(staged.condition.targetScale)||!finiteValues(staged.condition.targetOffset)
       ||!finiteValues(staged.features)||!finiteValues(staged.hyperScratch))return false;
    // Preserved recurrent.scratch is intentionally not interpreted or scanned.
    std::memcpy(&neural,&staged,sizeof(neural));
    return true;
}

bool snapD30GainsFromExistingNodeTargets(D30OwnerState& owner,float sampleRate) noexcept {
    const float outputDb=owner.audio[0].target,polarity=owner.audio[1].target;
    const float previousOutput=owner.outputGain.target,previousPolarity=owner.polarityGain.target;
    if(!finite(sampleRate)||!finite(outputDb)||!finite(polarity)
       ||!finite(previousOutput)||!finite(previousPolarity))return false;
    float desiredOutput;
    if(!::reloaded::dsp::amps::mac::macLinearGainFromDecibels(outputDb,desiredOutput))return false;
    const float desiredPolarity=std::round(polarity)>0.f?-1.f:1.f;
    std::uint32_t outputBits,polarityBits;
    if(!selectedTarget(previousOutput,desiredOutput,outputBits)
       ||!selectedTarget(previousPolarity,desiredPolarity,polarityBits))return false;
    owner.outputTiming.sampleRate=sampleRate;owner.polarityTiming.sampleRate=sampleRate;
    storeBits(owner.outputGain.target,outputBits);storeBits(owner.outputGain.current,outputBits);
    storeBits(owner.polarityGain.target,polarityBits);storeBits(owner.polarityGain.current,polarityBits);
    owner.outputGain.remainingSamples=0.f;owner.polarityGain.remainingSamples=0.f;
    return true;
}
} // namespace reloaded::dsp::amps::mac
