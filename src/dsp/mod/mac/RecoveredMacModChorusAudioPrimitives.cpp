#include "RecoveredMacModChorusAudioPrimitives.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace reloaded::dsp::mod::mac {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559
              &&std::numeric_limits<float>::radix==2
              &&std::numeric_limits<float>::digits==24
              &&std::numeric_limits<float>::max_exponent==128);

bool finiteWord(float value) noexcept {return std::isfinite(value);}

bool advancePairGain(ModPairGain& candidate) noexcept {
    if(!finiteWord(candidate.current)||!finiteWord(candidate.increment)
       ||!finiteWord(candidate.target)||!finiteWord(candidate.positiveStep)
       ||!finiteWord(candidate.negativeStep)||candidate.negativeStep>0.f
       ||candidate.positiveStep<0.f)return false;
    float current=std::fma(candidate.increment,16.f,candidate.current);
    if(!finiteWord(current))return false;
    const float difference=candidate.target-current;
    if(!finiteWord(difference))return false;
    const float delta=std::fmin(std::fmax(difference,candidate.negativeStep),candidate.positiveStep);
    float increment=delta*.0625f;
    if(!finiteWord(delta)||!finiteWord(increment))return false;
    constexpr float snapThreshold=0x1.0c6f7ap-20f; // binary32 bits0x358637bd.
    if(std::fabs(increment)<snapThreshold) {
        current=candidate.target;increment=0.f;
    }
    candidate.current=current;candidate.increment=increment;
    return true;
}
}

bool renderMacModChorusRamp32(float* output,ModBlockRamp& state) noexcept {
    if(output==nullptr||state.active>1u||!finiteWord(state.target)
       ||!finiteWord(state.factor)||!finiteWord(state.epsilon)||state.epsilon<0.f)
        return false;
    const float initial=state.active?state.current:state.target;
    if(!finiteWord(initial))return false;
    const float difference=state.target-initial;
    const float delta=difference*state.factor;
    if(!finiteWord(difference)||!finiteWord(delta))return false;
    std::array<float,32> values;
    values[0]=initial;
    values[1]=std::fma(difference,state.factor,initial); // NOT FMA(delta,1,initial).
    if(!finiteWord(values[1]))return false;
    for(unsigned i=2;i<32;++i) {
        values[i]=std::fma(delta,static_cast<float>(i),initial);
        if(!finiteWord(values[i]))return false;
    }
    const float error=state.target-values[31];
    if(!finiteWord(error))return false;
    const float distance=std::fabs(error);
    ModBlockRamp candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.current=values[31];
    if(distance<state.epsilon)candidate.active=0u;
    std::memcpy(output,values.data(),32u*sizeof(float));
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool processMacModChorusFilter32(float* audio,MacChorusFilterState& state) noexcept {
    if(audio==nullptr||!finiteWord(state.postScale)||!finiteWord(state.b0)
       ||!finiteWord(state.b1)||!finiteWord(state.b2)||!finiteWord(state.a1)
       ||!finiteWord(state.a2)||!finiteWord(state.history[0])
       ||!finiteWord(state.history[1]))return false;
    float h0=state.history[0],h1=state.history[1];
    std::array<float,32> values;
    for(unsigned i=0;i<32;++i) {
        const float x=audio[i];
        if(!finiteWord(x))return false;
        const float y=std::fma(x,state.b0,h0);
        const float temporary=std::fma(x,state.b1,h1);
        if(!finiteWord(y)||!finiteWord(temporary))return false;
        const float nextH0=std::fma(-y,state.a1,temporary);
        const float product=y*state.a2;
        if(!finiteWord(nextH0)||!finiteWord(product))return false;
        const float nextH1=std::fma(x,state.b2,-product);
        if(!finiteWord(nextH1))return false;
        values[i]=y;h0=nextH0;h1=nextH1;
    }
    // postScale is deliberately AFTER all32 recursions, never fed into history.
    for(auto& value:values) {
        value=state.postScale*value;
        if(!finiteWord(value))return false;
    }
    MacChorusFilterState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.history[0]=h0;candidate.history[1]=h1;
    std::memcpy(audio,values.data(),32u*sizeof(float));
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool processMacModChorusDelay32(float* audio,float* control,MacChorusDelayState& state) noexcept {
    const std::uint32_t capacity=state.capacities[0];
    if(audio==nullptr||control==nullptr||capacity==0u||capacity>4096u
       ||(capacity&(capacity-1u))!=0u||state.cursors[0]>=capacity
       ||!finiteWord(state.feedback))return false;
    for(const float coefficient:state.coefficients)if(!finiteWord(coefficient))return false;
    for(unsigned i=0;i<4;++i)if(!finiteWord(state.history[i]))return false;
    MacChorusDelayState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    std::array<float,32> values,shiftedControl;
    const auto& c=state.coefficients;
    float h0=state.history[0],h1=state.history[1],h2=state.history[2],h3=state.history[3];
    std::uint32_t write=state.cursors[0];const auto mask=capacity-1u;
    for(unsigned i=0;i<32;++i) {
        const float input=audio[i],position=control[i];
        if(!finiteWord(input)||!finiteWord(position))return false;
        const float p=position-1.f;
        if(!finiteWord(p)||p<-0x1p31f||p>=0x1p31f)return false;
        const auto integral=static_cast<std::int32_t>(p); // Checked, truncates to0.
        const float fraction=p-static_cast<float>(integral);
        const float fractionPlusOne=fraction+1.f;
        if(!finiteWord(fraction)||!finiteWord(fractionPlusOne))return false;
        const auto offset=static_cast<std::uint32_t>(integral); // Defined modulo2^32.
        const auto index0=(write+offset-1u)&mask;
        const auto index1=(write+offset-2u)&mask;
        const float ring0=candidate.ring[index0],ring1=candidate.ring[index1];
        if(!finiteWord(ring0)||!finiteWord(ring1))return false;
        const float interpolationProduct=fraction*ring1;
        if(!finiteWord(interpolationProduct))return false;
        const float delayed=std::fma(fractionPlusOne,ring0,-interpolationProduct);
        const float firstProduct=h0*c[1];
        if(!finiteWord(delayed)||!finiteWord(firstProduct))return false;
        float first=std::fma(delayed,c[0],firstProduct);
        if(!finiteWord(first))return false;
        first=std::fma(-c[2],h1,first);
        if(!finiteWord(first))return false;
        const float secondProduct=c[4]*h2;
        if(!finiteWord(secondProduct))return false;
        float second=std::fma(first,c[3],secondProduct);
        if(!finiteWord(second))return false;
        second=std::fma(-c[5],h3,second);
        if(!finiteWord(second))return false;
        const float stored=std::fma(second,state.feedback,input);
        if(!finiteWord(stored))return false;
        candidate.ring[write]=stored;values[i]=second;shiftedControl[i]=p;
        h0=delayed;h1=first;h2=first;h3=second;
        write=(write+1u)&mask;
    }
    candidate.history[0]=h0;candidate.history[1]=h1;
    candidate.history[2]=h2;candidate.history[3]=h3;
    // All four words use their original U32 cursor/capacity; no extra domains.
    for(unsigned i=0;i<4;++i)
        candidate.cursors[i]=(state.capacities[i]-1u)&(state.cursors[i]+32u);
    std::memcpy(audio,values.data(),32u*sizeof(float));
    std::memcpy(control,shiftedControl.data(),32u*sizeof(float));
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool mixMacModChorus32(float* wetAudio,const float* dryAudio,
                      ModPairGain& wet,ModPairGain& dry) noexcept {
    if(wetAudio==nullptr||dryAudio==nullptr)return false;
    ModPairGain wetCandidate,dryCandidate;
    std::memcpy(&wetCandidate,&wet,sizeof(wet));
    std::memcpy(&dryCandidate,&dry,sizeof(dry));
    if(!advancePairGain(wetCandidate)||!advancePairGain(dryCandidate))return false;
    float wetGain=wetCandidate.current,dryGain=dryCandidate.current;
    std::array<float,32> values;
    for(unsigned pair=0;pair<16;++pair) {
        for(unsigned lane=0;lane<2;++lane) {
            const unsigned i=2u*pair+lane;
            const float wetInput=wetAudio[i],dryInput=dryAudio[i];
            if(!finiteWord(wetInput)||!finiteWord(dryInput))return false;
            const float dryProduct=dryGain*dryInput;
            if(!finiteWord(dryProduct))return false;
            values[i]=std::fma(wetGain,wetInput,dryProduct);
            if(!finiteWord(values[i]))return false;
        }
        if(pair+1u<16u) { // Exactly15 additions; no discarded final overflow.
            wetGain=wetGain+wetCandidate.increment;
            dryGain=dryGain+dryCandidate.increment;
            if(!finiteWord(wetGain)||!finiteWord(dryGain))return false;
        }
    }
    // Do not commit the emitted last-pair gain: current stays advanced initial.
    std::memcpy(wetAudio,values.data(),32u*sizeof(float));
    std::memcpy(&wet,&wetCandidate,sizeof(wet));
    std::memcpy(&dry,&dryCandidate,sizeof(dry));return true;
}
} // namespace reloaded::dsp::mod::mac
