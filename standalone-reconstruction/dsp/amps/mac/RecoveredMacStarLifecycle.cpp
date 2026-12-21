#include "RecoveredMacStarLifecycle.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
std::uint32_t bits(float x) noexcept {std::uint32_t word;std::memcpy(&word,&x,4);return word;}
float value(std::uint32_t word) noexcept {float x;std::memcpy(&x,&word,4);return x;}
bool finite(float x) noexcept {return (bits(x)&0x7f800000u)!=0x7f800000u;}
void storeBits(float& x,std::uint32_t word) noexcept {std::memcpy(&x,&word,4);}
void operational(StarParameter64& n,std::uint32_t mode,std::uint32_t steps,
                 std::uint32_t target,std::uint32_t increment=0) noexcept {
    n.mode=mode;n.steps=steps;n.remaining=0;n.dirty=1;
    storeBits(n.target,target);storeBits(n.current,target);storeBits(n.increment,increment);
}
struct Range {std::uintptr_t begin,end;};
bool range(const void* pointer,std::size_t size,Range& out) noexcept {
    const auto p=reinterpret_cast<std::uintptr_t>(pointer);
    if(p==0||p>UINTPTR_MAX-size)return false;
    out={p,p+size};return true;
}
bool disjoint(const Range& a,const Range& b) noexcept {return a.end<=b.begin||b.end<=a.begin;}
template<class Values>bool finiteValues(const Values& values) noexcept {
    for(float x:values)if(!finite(x))return false;return true;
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

void seedStarOwnerOperationalDefaults(StarOwnerState& owner) noexcept {
    StarOwnerState staged;
    std::memcpy(&staged,&owner,sizeof(staged));
    for(unsigned i=0;i<8;++i){
        const std::uint32_t target=i==1?0x3e99999au:(i>=6?0u:0x3f000000u);
        operational(staged.publicStar[i],i==6?1u:0u,0,target);
        operational(staged.mono[i],i==6?1u:0u,i==1?96u:0u,target);
    }
    for(unsigned i=0;i<7;++i)operational(staged.inner[i],0,0,i==6?0u:0x3f000000u);
    operational(staged.audio[0],0,0,0,0x80000000u);
    operational(staged.audio[1],2,0,0,0x80000000u);
    staged.nativeCurrent.fill(.5f);staged.compensationLinear=0.f;
    staged.outputTiming={48000.f,20.f};staged.polarityTiming={48000.f,100.f};
    staged.outputGain={0.f,0.f,0.f};staged.polarityGain={0.f,0.f,0.f};
    std::memcpy(&owner,&staged,sizeof(owner));
}

bool applyStarNeuralPrepareEffect(const float* raw,const StarModelData& model,
                                  StarCoreState& neural) noexcept {
    if(reinterpret_cast<std::uintptr_t>(raw)&3u)return false;
    Range controls,weights,state;
    if(!range(raw,28,controls)||!range(&model,sizeof(model),weights)||!range(&neural,sizeof(neural),state)
       ||!disjoint(controls,weights)||!disjoint(controls,state)||!disjoint(weights,state))return false;
    if(bits(model.network.outputBias)!=0u)return false;
    StarNativeControls current;
    std::memcpy(current.data(),raw,28);
    if(!finiteValues(current))return false;
    StarCoreState staged;
    std::memcpy(&staged,&neural,sizeof(staged));
    staged.recurrent.hidden.fill(0.f);
    staged.condition.currentScale.fill(0.f);staged.condition.currentOffset.fill(0.f);
    if(!::reloaded::dsp::amps::mac::updateStarCondition(current,model,staged)
       ||!finiteValues(staged.condition.targetScale)||!finiteValues(staged.condition.targetOffset)
       ||!finiteValues(staged.features)||!finiteValues(staged.hyperScratch))return false;
    // Preserved recurrent.scratch is deliberately not inspected/canonicalised.
    std::memcpy(&neural,&staged,sizeof(neural));
    return true;
}

bool snapStarGainsFromExistingNodeTargets(StarOwnerState& owner,float sampleRate) noexcept {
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
    // No node, ms, old gain current/countdown or unrelated owner field is read.
    owner.outputTiming.sampleRate=sampleRate;owner.polarityTiming.sampleRate=sampleRate;
    storeBits(owner.outputGain.target,outputBits);storeBits(owner.outputGain.current,outputBits);
    storeBits(owner.polarityGain.target,polarityBits);storeBits(owner.polarityGain.current,polarityBits);
    owner.outputGain.remainingSamples=0.f;owner.polarityGain.remainingSamples=0.f;
    return true;
}

bool snapStarAudioGainStatesToTargets(GainState& output,GainState& polarity) noexcept {
    Range a,b;
    if(!range(&output,sizeof(output),a)||!range(&polarity,sizeof(polarity),b)||!disjoint(a,b))return false;
    const auto outputBits=bits(output.target),polarityBits=bits(polarity.target);
    if(!finite(value(outputBits))||!finite(value(polarityBits)))return false;
    storeBits(output.current,outputBits);storeBits(polarity.current,polarityBits);
    output.remainingSamples=0.f;polarity.remainingSamples=0.f;
    return true;
}
} // namespace reloaded::dsp::amps::mac
