#include "RecoveredPreparedMixedAmp.hpp"
#include "RecoveredMacStarActive.hpp"
#include "../RecoveredAmpPower.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Span {std::uintptr_t begin,end;};
bool span(const void* p,std::size_t bytes,Span& out) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(p);
    if(begin==0||begin>UINTPTR_MAX-bytes)return false;
    out={begin,begin+bytes};return true;
}
bool overlap(const Span& a,const Span& b) noexcept {
    return a.begin<b.end&&b.begin<a.end;
}
bool disjointSpans(float* audio,const StarModelData& model,
    PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    if(reinterpret_cast<std::uintptr_t>(audio)&3u)return false;
    std::array<Span,9> r;
    if(!span(audio,128,r[0])||!span(&state,sizeof(state),r[1])
       ||!span(&work,sizeof(work),r[2])||!span(&model,sizeof(model),r[3])
       ||!span(&d30ModelData(),sizeof(D30ModelData),r[4])
       ||!span(&leadFrontModelData(),sizeof(LeadFrontModelData),r[5])
       ||!span(&leadBackModelData(),sizeof(LeadBackModelData),r[6])
       ||!span(&leadAlternateFrontModelData(),sizeof(LeadAlternateFrontModelData),r[7])
       ||!span(&leadAlternateBackModelData(),sizeof(LeadAlternateBackModelData),r[8]))return false;
    // Only the first3 spans are writable. Read-only model spans may coincide.
    for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<r.size();++j)
        if(overlap(r[i],r[j]))return false;
    return true;
}
template<std::size_t N>bool finite(const std::array<float,N>& a,
                                 std::size_t used=N) noexcept {
    for(std::size_t i=0;i<used;++i)if(!std::isfinite(a[i]))return false;
    return true;
}
bool finite(const GainState& s) noexcept {
    return std::isfinite(s.current)&&std::isfinite(s.target)&&std::isfinite(s.remainingSamples);
}
bool finiteTiming(const GainTiming& t,bool macOrder) noexcept {
    if(!std::isfinite(t.sampleRate)||!std::isfinite(t.smoothingMilliseconds))return false;
    const float first=macOrder?t.sampleRate*.001f:t.smoothingMilliseconds*t.sampleRate;
    const float samples=macOrder?first*t.smoothingMilliseconds:first*.001f;
    if(!std::isfinite(first)||!std::isfinite(samples))return false;
    const float whole=std::floor(samples),remainder=std::fmod(whole,32.f);
    float aligned;
    if(macOrder)aligned=(remainder<16.f?whole:whole+32.f)-remainder;
    else {aligned=whole-remainder;if(remainder>=16.f)aligned=aligned+32.f;}
    return std::isfinite(std::round(aligned));
}
bool finite(const D30Controls& c) noexcept {
    return std::isfinite(c.volume)&&std::isfinite(c.bass)
        &&std::isfinite(c.cut)&&std::isfinite(c.master);
}
bool finite(const LeadControls& c) noexcept {
    return std::isfinite(c.master)&&std::isfinite(c.presence)&&std::isfinite(c.bright)
        &&std::isfinite(c.shift)&&std::isfinite(c.gain)&&std::isfinite(c.bass)
        &&std::isfinite(c.middle)&&std::isfinite(c.treble)&&std::isfinite(c.volume)
        &&std::isfinite(c.internalContinuous)&&std::isfinite(c.internalBoolean);
}
bool finite(const AmpParameterRamp& n) noexcept {
    return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);
}
unsigned nativeId(unsigned slot) noexcept {return slot<5?slot:slot+8;}
unsigned publicMode(unsigned id) noexcept {return id==23?1u:(id==15||id==16?2u:0u);}
bool publicNode(const AmpParameterRamp& n,unsigned id) noexcept {
    return finite(n)&&n.mode==publicMode(id)&&n.steps==(id==3?256u:0u);
}
bool ring(const RingDelay128State& r) noexcept {
    return r.writeIndex<128&&finite(r.samples);
}
bool controlsAndStructure(const PreparedMixedAmpState& s) noexcept {
    for(unsigned slot=0;slot<16;++slot)
        if(!publicNode(s.otherPublic[slot],nativeId(slot)))return false;
    if(!finite(s.leadMaster)||s.leadMaster.mode!=0||s.leadMaster.steps!=96
       ||!finite(s.cleanControls)||!finite(s.leadControls))return false;
    const auto& c=s.clean;const auto& l=s.lead;const auto& r=s.router;
    if(!finite(c.controls)||!std::isfinite(c.compensationGain)
       ||!finite(c.outputGain)||!finite(c.polarityGain)
       ||!finiteTiming(c.outputTiming,false)||!finiteTiming(c.polarityTiming,false))return false;
    if(!finite(l.controls)||!finite(l.frontControls)||!finite(l.backControls)
       ||!finite(l.frontGain)||!finite(l.backPreGain)||!finite(l.backPostGain)
       ||!finite(l.shiftGain)||!finite(l.shiftPolarity)||!ring(l.alignment)
       ||l.currentPath>=2||l.requestedPath>=2||l.alignmentPath>=2
       ||!finiteTiming(l.outputTiming,false)||!finiteTiming(l.polarityTiming,false)
       ||!finiteTiming(l.fadeTiming,false))return false;
    for(unsigned i=0;i<2;++i)
        if(!finite(l.outputGain[i])||!finite(l.polarityGain[i])||!finite(l.pathFade[i]))return false;
    if(r.currentModel>=3||r.requestedModel>=3||r.pending>1)return false;
    for(unsigned i=0;i<3;++i)
        if(!ring(r.alignment[i])||!finite(r.modelFade[i])||!finiteTiming(r.fadeTiming[i],true))return false;
    // clean.alignment and Star opaque metadata are intentionally not read.
    return true;
}
template<class State>bool condition(const State& s,std::size_t used) noexcept {
    return finite(s.condition.targetScale,used)&&finite(s.condition.targetOffset,used)
        &&finite(s.features)&&finite(s.hyperScratch);
}
bool condition(const LeadAlternateState& s) noexcept {
    return finite(s.recurrent.targetScale)&&finite(s.recurrent.targetBias)
        &&finite(s.features)&&finite(s.hyperScratch);
}
bool conditioned(const PreparedMixedAmpState& s) noexcept {
    return condition(s.clean.neural,288)&&condition(s.lead.front,192)
        &&condition(s.lead.back,96)&&condition(s.lead.alternateFront)
        &&condition(s.lead.alternateBack)&&condition(s.starNeural,288);
}
template<class State>bool neuralCurrent(const State& s,unsigned conditions,
                                        unsigned hidden,bool after) noexcept {
    return finite(s.condition.currentScale,conditions)
        &&finite(s.condition.currentOffset,conditions)&&finite(s.recurrent.hidden,hidden)
        &&(!after||finite(s.recurrent.scratch));
}
bool neuralCurrent(const LeadAlternateState& s) noexcept {
    return finite(s.recurrent.scale)&&finite(s.recurrent.bias)&&finite(s.recurrent.hidden);
}
bool selectedNeural(const PreparedMixedAmpState& s,unsigned selected,
                    unsigned leadPath,bool after) noexcept {
    if(selected==0)return neuralCurrent(s.clean.neural,288,48,after);
    if(selected==1)return neuralCurrent(s.starNeural,288,48,after);
    if(leadPath==0)return neuralCurrent(s.lead.front,192,32,after)
        &&neuralCurrent(s.lead.back,96,16,after);
    return neuralCurrent(s.lead.alternateFront)&&neuralCurrent(s.lead.alternateBack);
}
bool deliver(unsigned id,float value,PreparedMixedAmpState& s) noexcept {
    switch(id){
        case 0:s.cleanControls.volume=value;break;
        case 1:s.cleanControls.bass=value;break;
        case 2:s.cleanControls.cut=value;break;
        case 3:s.cleanControls.master=value;break;
        case 4:setD30MonoOutputDecibels(value,s.clean);break;
        case 13:{auto n=s.leadMaster;setAmpParameterTarget(n,value);
            if(!finite(n))return false;s.leadMaster=n;break;}
        case 14:s.leadControls.presence=value;break;
        case 15:s.leadControls.bright=value;break;
        case 16:s.leadControls.shift=value;break;
        case 17:s.leadControls.gain=value;break;
        case 18:s.leadControls.bass=value;break;
        case 19:s.leadControls.middle=value;break;
        case 20:s.leadControls.treble=value;break;
        case 21:s.leadControls.volume=value;break;
        case 22:setLeadMonoOutputDecibels(value,s.lead);break;
        case 23:return requestMacAmpModel(value,s.router);
        default:return false;
    }
    return true;
}
bool advanceControls(PreparedMixedAmpState& s,const StarModelData& model) noexcept {
    for(unsigned slot=0;slot<16;++slot){
        float value;
        if(advanceAmpParameterBlock(s.otherPublic[slot],value)
           &&(!std::isfinite(value)||!deliver(nativeId(slot),value,s)))return false;
    }
    float value;
    if(advanceAmpParameterBlock(s.leadMaster,value)){
        if(!std::isfinite(value))return false;s.leadControls.master=value;
    }
    setD30MonoControls(s.cleanControls,s.clean);
    setLeadMonoControls(s.leadControls,s.lead);
    // This preserves the current OWN PE control phase, including inactive
    // target conditioning and the later repeated active-body conditioners.
    updateD30Condition(s.clean.controls,d30ModelData(),s.clean.neural);
    const std::array<bool,3> categories{{bool(s.lead.categories[0]),
        bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    updateLeadFrontCondition(s.lead.frontControls,categories,s.lead.front);
    updateLeadBackCondition(s.lead.backControls,s.lead.back);
    updateLeadAlternateFrontCondition(s.lead.frontControls,categories,s.lead.alternateFront);
    updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    return advanceOwner32(s.starOwner,model,s.starNeural);
}
void multiply(float* samples,float gain) noexcept {
    for(unsigned i=0;i<32;++i)samples[i]=gain*samples[i];
}
void cleanBody(float* samples,void* context) noexcept {
    auto& s=*static_cast<D30MonoState*>(context);
    // Exact old OWN PE combo active branch. No embedded D30 ring/unity mix.
    multiply(samples,pow10ForAudio(-.75f));
    updateD30Condition(s.controls,d30ModelData(),s.neural);
    processD30NeuralBlock32(samples,samples,s.neural);
    multiply(samples,s.compensationGain);multiply(samples,pow10ForAudio(.05f));
    processGainBlock32(samples,s.outputGain);processGainBlock32(samples,s.polarityGain);
}
struct StarContext {
    PreparedMixedAmpState* state;const StarModelData* model;bool accepted;
};
static_assert(sizeof(StarContext)==24);
void starBody(float* samples,void* context) noexcept {
    auto& c=*static_cast<StarContext*>(context);auto& s=*c.state;
    c.accepted=processStarActiveBlock32(samples,samples,s.starOwner.nativeCurrent,
        s.starOwner.compensationLinear,*c.model,s.starNeural,
        s.starOwner.outputGain,s.starOwner.polarityGain);
}
void leadBody(float* samples,void* context) noexcept {
    processLeadMonoBlock32(samples,*static_cast<LeadMonoState*>(context));
}
} // namespace

bool setPreparedMixedAmpTarget(PreparedMixedAmpState& s,AmpParameterId parameter,
                              float value) noexcept {
    const auto id=static_cast<unsigned>(parameter);
    if(id>=24||!std::isfinite(value))return false;
    if(id>=5&&id<=12)return setPublicNativePhysicalTarget(s.starOwner,id,value);
    auto& destination=s.otherPublic[id<5?id:id-8];
    if(!publicNode(destination,id))return false;
    auto staged=destination;setAmpParameterTarget(staged,value);
    if(!finite(staged))return false;
    destination=staged;return true;
}

bool processPreparedMixedAmpBlock32(float* samples,const StarModelData& model,
    PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    if(!disjointSpans(samples,model,state,work))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return false;
    std::memcpy(&work.staged,&state,sizeof(state));
    std::memcpy(work.audio.data(),samples,128);
    auto& s=work.staged;
    if(!controlsAndStructure(s)||!advanceControls(s,model)
       ||!controlsAndStructure(s)||!conditioned(s))return false;
    const unsigned selected=s.router.currentModel,leadPath=s.lead.currentPath;
    if(!selectedNeural(s,selected,leadPath,false))return false;
    StarContext star{&s,&model,true};
    const std::array<MacAmpActiveBody32,3> bodies{{
        {cleanBody,&s.clean},{starBody,&star},{leadBody,&s.lead}}};
    if(!processMacAmpRoutingBlock32(work.audio.data(),bodies,s.router)||!star.accepted
       ||!finite(work.audio)||!controlsAndStructure(s)||!conditioned(s)
       ||!finite(s.starOwner.outputGain)||!finite(s.starOwner.polarityGain)
       ||!selectedNeural(s,selected,leadPath,true))return false;
    std::memcpy(&state,&s,sizeof(state));
    std::memcpy(samples,work.audio.data(),128);
    return true;
}
} // namespace reloaded::dsp::amps::mac
