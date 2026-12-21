#include "RecoveredMacGainOwner.hpp"
#include "RecoveredMacGainControls.hpp"
#include "RecoveredMacMonoGain.hpp"
#include "RecoveredMacStereoGain.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
bool finite(float x) noexcept {
    std::uint32_t word;std::memcpy(&word,&x,4);
    return (word&0x7f800000u)!=0x7f800000u;
}
bool profile(const StarParameter64& n,unsigned index) noexcept {
    return n.mode==(index?2u:0u)&&n.steps==0;
}
bool callback(MacGainOwnerState& s,unsigned index,float emitted) noexcept {
    const auto update=index?setMacGainPolarity(s.polarity.gain,s.polarity.timing,emitted)
                           :setMacGainDecibels(s.magnitude.gain,s.magnitude.timing,emitted);
    return update!=GainControlUpdate::rejected;
}
bool force(MacGainOwnerState& s) noexcept {
    if(!profile(s.nodes[0],0)||!profile(s.nodes[1],1))return false;
    for(unsigned i=0;i<2;++i){
        float emitted;
        if(!forceStarParameter64(s.nodes[i],emitted)||!callback(s,i,emitted))return false;
    }
    return true;
}
bool tick(MacGainOwnerState& s) noexcept {
    if(!profile(s.nodes[0],0)||!profile(s.nodes[1],1))return false;
    for(unsigned i=0;i<2;++i){
        if(s.nodes[i].dirty==0)continue;
        float emitted;
        if(!advanceStarParameter64(s.nodes[i],emitted)||!callback(s,i,emitted))return false;
    }
    return true;
}
bool selected(float previous,float desired,float& result) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    const float difference=previous-desired;
    if(!finite(difference))return false;
    result=std::fabs(difference)>epsilon?desired:previous;
    return true;
}
bool snap(MacGainOwnerState& s,float sampleRate) noexcept {
    if(!finite(sampleRate)||!(sampleRate>0.f)
       ||!finite(s.nodes[0].target)||!finite(s.nodes[1].target)
       ||!finite(s.magnitude.gain.target)||!finite(s.polarity.gain.target))return false;
    float magnitude,selectedMagnitude,selectedPolarity;
    if(!macLinearGainFromDecibels(s.nodes[0].target,magnitude))return false;
    const float polarity=std::round(s.nodes[1].target)>0.f?-1.f:1.f;
    if(!selected(s.magnitude.gain.target,magnitude,selectedMagnitude)
       ||!selected(s.polarity.gain.target,polarity,selectedPolarity))return false;
    // All reads and fallible calculations complete before the first store.
    s.magnitude.timing.sampleRate=sampleRate;s.polarity.timing.sampleRate=sampleRate;
    s.magnitude.gain.current=selectedMagnitude;s.magnitude.gain.target=selectedMagnitude;
    s.polarity.gain.current=selectedPolarity;s.polarity.gain.target=selectedPolarity;
    s.magnitude.gain.remainingSamples=0.f;s.polarity.gain.remainingSamples=0.f;
    return true;
}
bool finiteGain(const GainState& s) noexcept {
    return finite(s.current)&&finite(s.target)&&finite(s.remainingSamples);
}
bool finiteRamp(const GainState& s) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!finiteGain(s))return false;
    // The leaf evaluates this subtraction even when remaining<=0.
    const float difference=s.target-s.current;
    if(!finite(difference))return false;
    if(std::fabs(difference)>epsilon&&s.remainingSamples>0.f){
        const float scaled=difference*32.f;
        const float delta=scaled/s.remainingSamples;
        const float endpoint=s.current+delta;
        if(!finite(scaled)||!finite(delta)||!finite(endpoint)
           ||!finite(s.remainingSamples-32.f))return false;
        float coefficient=s.current;
        for(unsigned i=1;i<32;++i){
            coefficient=std::fma(delta,.03125f,coefficient);
            if(!finite(coefficient))return false;
        }
    }
    return true;
}
bool finiteAudio(const float* samples) noexcept {
    for(unsigned i=0;i<32;++i)if(!finite(samples[i]))return false;
    return true;
}
struct Span {std::uintptr_t begin,end;};
bool span(const void* pointer,std::size_t bytes,Span& result) noexcept {
    const auto start=reinterpret_cast<std::uintptr_t>(pointer);
    if(start==0||start>UINTPTR_MAX-bytes)return false;
    result={start,start+bytes};return true;
}
bool audioSpans(float* left,float* right,MacGainOwnerState& s,
                MacGainOwnerWork& w,bool stereo) noexcept {
    if((reinterpret_cast<std::uintptr_t>(left)
        |(stereo?reinterpret_cast<std::uintptr_t>(right):0u))&3u)return false;
    std::array<Span,4> spans;
    if(!span(&s,sizeof(s),spans[0])||!span(&w,sizeof(w),spans[1])
       ||!span(left,128,spans[2])||(stereo&&!span(right,128,spans[3])))return false;
    const unsigned count=stereo?4u:3u;
    for(unsigned i=0;i<count;++i)for(unsigned j=i+1;j<count;++j)
        if(spans[i].begin<spans[j].end&&spans[j].begin<spans[i].end)return false;
    return true;
}
bool process(float* left,float* right,MacGainOwnerState& s,
             MacGainOwnerWork& w,bool stereo) noexcept {
    if(!audioSpans(left,right,s,w,stereo)||!finiteAudio(left)
       ||(stereo&&!finiteAudio(right)))return false;
    std::memcpy(&w.staged,&s,sizeof(s));
    std::memcpy(w.left.data(),left,128);
    if(stereo)std::memcpy(w.right.data(),right,128);
    if(!tick(w.staged)||!finiteGain(w.staged.magnitude.gain)
       ||!finiteGain(w.staged.polarity.gain))return false;
    for(unsigned i=0;i<2;++i){
        auto& gain=i?w.staged.polarity.gain:w.staged.magnitude.gain;
        if(!finiteRamp(gain))return false;
        if(stereo)processStereoGainBlock32(w.left.data(),w.right.data(),gain);
        else processMonoGainBlock32(w.left.data(),gain);
        if(!finiteGain(gain)||!finiteAudio(w.left.data())
           ||(stereo&&!finiteAudio(w.right.data())))return false;
    }
    std::memcpy(&s,&w.staged,sizeof(s));
    std::memcpy(left,w.left.data(),128);
    if(stereo)std::memcpy(right,w.right.data(),128);
    return true;
}
} // namespace

void seedMacGainOwnerOperationalFields(MacGainOwnerState& s) noexcept {
    for(unsigned i=0;i<2;++i){
        auto& n=s.nodes[i];n.mode=i?2u:0u;n.target=0.f;n.dirty=1;
        n.steps=0;n.remaining=0;n.increment=0.f;n.current=0.f;
    }
    s.magnitude.timing={48000.f,20.f};s.magnitude.gain={0.f,0.f,0.f};
    s.polarity.timing={48000.f,100.f};s.polarity.gain={0.f,0.f,0.f};
}
bool setMacGainOwnerPhysicalTarget(MacGainOwnerState& s,MacGainPhysicalParameter p,
                                   float physical) noexcept {
    const unsigned index=static_cast<unsigned>(p);
    if(index>1||!finite(physical)||physical<(index?0.f:-96.f)
       ||physical>(index?1.f:96.f)||!profile(s.nodes[index],index))return false;
    MacGainOwnerState staged;std::memcpy(&staged,&s,sizeof(s));
    if(!setStarParameter64Target(staged.nodes[index],physical))return false;
    std::memcpy(&s,&staged,sizeof(s));return true;
}
bool snapMacGainOwnerFromExistingTargets(MacGainOwnerState& s,float sampleRate) noexcept {
    return snap(s,sampleRate);
}
bool forceMacGainOwnerNodes2(MacGainOwnerState& s) noexcept {
    MacGainOwnerState staged;std::memcpy(&staged,&s,sizeof(s));
    if(!force(staged))return false;
    std::memcpy(&s,&staged,sizeof(s));return true;
}
bool prepareMacGainOwnerNumerical(MacGainOwnerState& s,float sampleRate) noexcept {
    MacGainOwnerState staged;std::memcpy(&staged,&s,sizeof(s));
    if(!snap(staged,sampleRate)||!force(staged))return false;
    std::memcpy(&s,&staged,sizeof(s));return true;
}
bool advanceMacGainOwnerNodes32(MacGainOwnerState& s) noexcept {
    MacGainOwnerState staged;std::memcpy(&staged,&s,sizeof(s));
    if(!tick(staged))return false;
    std::memcpy(&s,&staged,sizeof(s));return true;
}
bool processMacGainOwnerMonoBlock32(float* samples,MacGainOwnerState& s,
                                    MacGainOwnerWork& w) noexcept {
    return process(samples,nullptr,s,w,false);
}
bool processMacGainOwnerStereoBlock32(float* left,float* right,MacGainOwnerState& s,
                                      MacGainOwnerWork& w) noexcept {
    return process(left,right,s,w,true);
}
} // namespace reloaded::dsp::amps::mac
