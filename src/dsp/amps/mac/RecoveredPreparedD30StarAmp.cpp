#include "RecoveredPreparedD30StarAmp.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarActive.hpp"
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
bool overlap(const Span& a,const Span& b) noexcept {return a.begin<b.end&&b.begin<a.end;}
bool disjointSpans(float* audio,const StarModelData& star,
    PreparedD30StarAmpState& state,PreparedD30StarAmpWork& work) noexcept {
    if(reinterpret_cast<std::uintptr_t>(audio)&3u)return false;
    std::array<Span,9> r;
    if(!span(audio,128,r[0])||!span(&state,sizeof(state),r[1])
       ||!span(&work,sizeof(work),r[2])||!span(&star,sizeof(star),r[3])
       ||!span(&macD30ModelData(),sizeof(D30ModelData),r[4])
       ||!span(&leadFrontModelData(),sizeof(LeadFrontModelData),r[5])
       ||!span(&leadBackModelData(),sizeof(LeadBackModelData),r[6])
       ||!span(&leadAlternateFrontModelData(),sizeof(LeadAlternateFrontModelData),r[7])
       ||!span(&leadAlternateBackModelData(),sizeof(LeadAlternateBackModelData),r[8]))return false;
    // Read-only models may coincide; each writable span must be separate.
    for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<r.size();++j)
        if(overlap(r[i],r[j]))return false;
    return true;
}
template<std::size_t N>bool finite(const std::array<float,N>& a,std::size_t used=N) noexcept {
    for(std::size_t i=0;i<used;++i)if(!std::isfinite(a[i]))return false;
    return true;
}
bool finite(const GainState& g) noexcept {
    return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);
}
template<class Node>bool finiteNode(const Node& n) noexcept {
    return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);
}
bool timing(const GainTiming& t,bool macOrder) noexcept {
    if(t.sampleRate!=48000.f||!std::isfinite(t.smoothingMilliseconds))return false;
    const float first=macOrder?t.sampleRate*.001f:t.smoothingMilliseconds*t.sampleRate;
    const float samples=macOrder?first*t.smoothingMilliseconds:first*.001f;
    if(!std::isfinite(first)||!std::isfinite(samples))return false;
    const float whole=std::floor(samples),remainder=std::fmod(whole,32.f);
    float aligned;
    if(macOrder)aligned=(remainder<16.f?whole:whole+32.f)-remainder;
    else {aligned=whole-remainder;if(remainder>=16.f)aligned=aligned+32.f;}
    return std::isfinite(std::round(aligned));
}
bool macGains(const GainState& output,const GainState& polarity,
              const GainTiming& outTime,const GainTiming& polTime) noexcept {
    return finite(output)&&finite(polarity)&&timing(outTime,true)&&timing(polTime,true);
}
bool owner(const D30OwnerState& s) noexcept {
    for(unsigned i=0;i<5;++i)
        if(!finiteNode(s.publicD30[i])||s.publicD30[i].mode!=0
           ||s.publicD30[i].steps!=(i==3?256u:0u)
           ||!finiteNode(s.mono[i])||s.mono[i].mode!=0||s.mono[i].steps!=0)return false;
    for(const auto& n:s.inner)if(!finiteNode(n)||n.mode!=0||n.steps!=0)return false;
    for(unsigned i=0;i<2;++i)
        if(!finiteNode(s.audio[i])||s.audio[i].mode!=(i==0?0u:2u)||s.audio[i].steps!=0)return false;
    return finite(s.nativeCurrent)&&std::isfinite(s.levels.inputLinear)
        &&std::isfinite(s.levels.compensationLinear)&&std::isfinite(s.levels.outputLinear)
        &&macGains(s.outputGain,s.polarityGain,s.outputTiming,s.polarityTiming);
}
bool owner(const StarOwnerState& s) noexcept {
    for(unsigned i=0;i<8;++i){const auto mode=i==6?1u:0u;
        if(!finiteNode(s.publicStar[i])||s.publicStar[i].mode!=mode||s.publicStar[i].steps!=0
           ||!finiteNode(s.mono[i])||s.mono[i].mode!=mode||s.mono[i].steps!=(i==1?96u:0u))return false;}
    for(const auto& n:s.inner)if(!finiteNode(n)||n.mode!=0||n.steps!=0)return false;
    for(unsigned i=0;i<2;++i)
        if(!finiteNode(s.audio[i])||s.audio[i].mode!=(i==0?0u:2u)||s.audio[i].steps!=0)return false;
    return finite(s.nativeCurrent)&&std::isfinite(s.compensationLinear)
        &&macGains(s.outputGain,s.polarityGain,s.outputTiming,s.polarityTiming);
}
unsigned publicMode(unsigned id) noexcept {return id==23?1u:(id==15||id==16?2u:0u);}
bool publicNode(const AmpParameterRamp& n,unsigned id) noexcept {
    return finiteNode(n)&&n.mode==publicMode(id)&&n.steps==0;
}
bool finite(const LeadControls& c) noexcept {
    return std::isfinite(c.master)&&std::isfinite(c.presence)&&std::isfinite(c.bright)
        &&std::isfinite(c.shift)&&std::isfinite(c.gain)&&std::isfinite(c.bass)
        &&std::isfinite(c.middle)&&std::isfinite(c.treble)&&std::isfinite(c.volume)
        &&std::isfinite(c.internalContinuous)&&std::isfinite(c.internalBoolean);
}
bool ring(const RingDelay128State& r) noexcept {return r.writeIndex<128&&finite(r.samples);}
bool controlsAndStructure(const PreparedD30StarAmpState& s) noexcept {
    if(!owner(s.d30Owner)||!owner(s.starOwner)||!finite(s.leadControls)
       ||!finiteNode(s.leadMaster)||s.leadMaster.mode!=0||s.leadMaster.steps!=96)return false;
    for(unsigned i=0;i<11;++i)if(!publicNode(s.otherPublic[i],i+13))return false;
    const auto& l=s.lead;const auto& r=s.router;
    if(!finite(l.controls)||!finite(l.frontControls)||!finite(l.backControls)
       ||!finite(l.frontGain)||!finite(l.backPreGain)||!finite(l.backPostGain)
       ||!finite(l.shiftGain)||!finite(l.shiftPolarity)||!ring(l.alignment)
       ||l.currentPath>=2||l.requestedPath>=2||l.alignmentPath>=2
       ||!timing(l.outputTiming,false)||!timing(l.polarityTiming,false)||!timing(l.fadeTiming,false))return false;
    for(unsigned i=0;i<2;++i)
        if(!finite(l.outputGain[i])||!finite(l.polarityGain[i])||!finite(l.pathFade[i]))return false;
    if(r.currentModel>=3||r.requestedModel>=3||r.pending>1)return false;
    for(unsigned i=0;i<3;++i)
        if(!ring(r.alignment[i])||!finite(r.modelFade[i])||!timing(r.fadeTiming[i],true))return false;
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
bool conditioned(const PreparedD30StarAmpState& s) noexcept {
    return condition(s.d30Neural,288)&&condition(s.starNeural,288)
        &&condition(s.lead.front,192)&&condition(s.lead.back,96)
        &&condition(s.lead.alternateFront)&&condition(s.lead.alternateBack);
}
template<class State>bool neuralCurrent(const State& s,unsigned conditions,unsigned hidden,bool after) noexcept {
    return finite(s.condition.currentScale,conditions)&&finite(s.condition.currentOffset,conditions)
        &&finite(s.recurrent.hidden,hidden)&&(!after||finite(s.recurrent.scratch));
}
bool neuralCurrent(const LeadAlternateState& s) noexcept {
    return finite(s.recurrent.scale)&&finite(s.recurrent.bias)&&finite(s.recurrent.hidden);
}
bool selectedNeural(const PreparedD30StarAmpState& s,unsigned selected,unsigned path,bool after) noexcept {
    if(selected==0)return neuralCurrent(s.d30Neural,288,48,after);
    if(selected==1)return neuralCurrent(s.starNeural,288,48,after);
    if(path==0)return neuralCurrent(s.lead.front,192,32,after)&&neuralCurrent(s.lead.back,96,16,after);
    return neuralCurrent(s.lead.alternateFront)&&neuralCurrent(s.lead.alternateBack);
}
bool deliverLeadOrSelector(unsigned id,float value,PreparedD30StarAmpState& s) noexcept {
    switch(id){
        case 13:{auto n=s.leadMaster;setAmpParameterTarget(n,value);
            if(!finiteNode(n))return false;s.leadMaster=n;break;}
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
bool advanceControls(PreparedD30StarAmpState& s,const StarModelData& star) noexcept {
    // Literal public24 boundary: no downstream stage before the whole pass.
    if(!advanceOwnerPublic32(s.d30Owner)||!advanceOwnerPublic32(s.starOwner))return false;
    for(unsigned i=0;i<11;++i){float value;
        if(advanceAmpParameterBlock(s.otherPublic[i],value)
           &&(!std::isfinite(value)||!deliverLeadOrSelector(i+13,value,s)))return false;}
    if(!advanceOwnerDownstream32(s.d30Owner,macD30ModelData(),s.d30Neural)
       ||!advanceOwnerDownstream32(s.starOwner,star,s.starNeural))return false;
    float value;
    if(advanceAmpParameterBlock(s.leadMaster,value)){
        if(!std::isfinite(value))return false;s.leadControls.master=value;}
    setLeadMonoControls(s.leadControls,s.lead);
    const std::array<bool,3> categories{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    updateLeadFrontCondition(s.lead.frontControls,categories,s.lead.front);
    updateLeadBackCondition(s.lead.backControls,s.lead.back);
    updateLeadAlternateFrontCondition(s.lead.frontControls,categories,s.lead.alternateFront);
    updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    return true;
}
struct D30Context {PreparedD30StarAmpState* state;bool accepted;};
void d30Body(float* samples,void* context) noexcept {
    auto& c=*static_cast<D30Context*>(context);auto& s=*c.state;auto& o=s.d30Owner;
    c.accepted=processD30ActiveBlock32(samples,samples,o.nativeCurrent,o.levels,macD30ModelData(),
        s.d30Neural,o.outputGain,o.polarityGain);
}
struct StarContext {PreparedD30StarAmpState* state;const StarModelData* model;bool accepted;};
void starBody(float* samples,void* context) noexcept {
    auto& c=*static_cast<StarContext*>(context);auto& s=*c.state;auto& o=s.starOwner;
    c.accepted=processStarActiveBlock32(samples,samples,o.nativeCurrent,o.compensationLinear,
        *c.model,s.starNeural,o.outputGain,o.polarityGain);
}
void leadBody(float* samples,void* context) noexcept {
    processLeadMonoBlock32(samples,*static_cast<LeadMonoState*>(context));
}
} // namespace
bool setPreparedD30StarAmpTarget(PreparedD30StarAmpState& s,AmpParameterId parameter,float value) noexcept {
    const auto id=static_cast<unsigned>(parameter);
    if(id>=24||!std::isfinite(value))return false;
    if(id<5)return setPublicNativePhysicalTarget(s.d30Owner,id,value);
    if(id<13)return setPublicNativePhysicalTarget(s.starOwner,id,value);
    auto& destination=s.otherPublic[id-13];
    if(!publicNode(destination,id))return false;
    auto staged=destination;setAmpParameterTarget(staged,value);
    if(!finiteNode(staged))return false;
    destination=staged;return true;
}
bool processPreparedD30StarAmpBlock32(float* samples,const StarModelData& star,
    PreparedD30StarAmpState& state,PreparedD30StarAmpWork& work) noexcept {
    if(!disjointSpans(samples,star,state,work))return false;
    for(unsigned i=0;i<32;++i)if(!std::isfinite(samples[i]))return false;
    std::memcpy(&work.staged,&state,sizeof(state));std::memcpy(work.audio.data(),samples,128);
    auto& s=work.staged;
    if(!controlsAndStructure(s)||!advanceControls(s,star)||!controlsAndStructure(s)||!conditioned(s))return false;
    const unsigned selected=s.router.currentModel,path=s.lead.currentPath;
    if(!selectedNeural(s,selected,path,false))return false;
    D30Context d30{&s,true};StarContext starContext{&s,&star,true};
    const std::array<MacAmpActiveBody32,3> bodies{{{d30Body,&d30},{starBody,&starContext},{leadBody,&s.lead}}};
    if(!processMacAmpRoutingBlock32(work.audio.data(),bodies,s.router)||!d30.accepted||!starContext.accepted
       ||!finite(work.audio)||!controlsAndStructure(s)||!conditioned(s)
       ||!selectedNeural(s,selected,path,true))return false;
    std::memcpy(&state,&s,sizeof(state));std::memcpy(samples,work.audio.data(),128);
    return true;
}
} // namespace reloaded::dsp::amps::mac
