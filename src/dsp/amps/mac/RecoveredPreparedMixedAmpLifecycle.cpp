#include "RecoveredPreparedMixedAmpLifecycle.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
constexpr float internalRate=48000.f;
struct Span {std::uintptr_t begin,end;};
bool span(const void* p,std::size_t bytes,Span& out) noexcept {
    const auto begin=reinterpret_cast<std::uintptr_t>(p);
    if(begin==0||begin>UINTPTR_MAX-bytes)return false;
    out={begin,begin+bytes};return true;
}
bool overlaps(const Span& a,const Span& b) noexcept {
    return a.begin<b.end&&b.begin<a.end;
}
bool preflight(const PreparedMixedAmpPeSlice* pe,
    const PreparedMixedAmpPhysical24* values,const StarModelData& model,
    PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    std::array<Span,10> r;unsigned count=8;
    if(!span(&state,sizeof(state),r[0])||!span(&work,sizeof(work),r[1])
       ||!span(&model,sizeof(model),r[2])||!span(&d30ModelData(),sizeof(D30ModelData),r[3])
       ||!span(&leadFrontModelData(),sizeof(LeadFrontModelData),r[4])
       ||!span(&leadBackModelData(),sizeof(LeadBackModelData),r[5])
       ||!span(&leadAlternateFrontModelData(),sizeof(LeadAlternateFrontModelData),r[6])
       ||!span(&leadAlternateBackModelData(),sizeof(LeadAlternateBackModelData),r[7]))return false;
    if(pe&&!span(pe,sizeof(*pe),r[count++]))return false;
    if(values&&!span(values,sizeof(*values),r[count++]))return false;
    for(unsigned i=0;i<2;++i)for(unsigned j=i+1;j<count;++j)
        if(overlaps(r[i],r[j]))return false;
    return true;
}
template<std::size_t N>bool finite(const std::array<float,N>& a,
                                 std::size_t used=N) noexcept {
    for(std::size_t i=0;i<used;++i)if(!std::isfinite(a[i]))return false;
    return true;
}
bool finite(const AmpParameterRamp& n) noexcept {
    return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);
}
bool finite(const StarParameter64& n) noexcept {
    return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);
}
bool finite(const GainState& g) noexcept {
    return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);
}
bool timing(const GainTiming& t,bool macOrder) noexcept {
    if(t.sampleRate!=internalRate||!std::isfinite(t.smoothingMilliseconds))return false;
    const float first=macOrder?t.sampleRate*.001f:t.smoothingMilliseconds*t.sampleRate;
    const float samples=macOrder?first*t.smoothingMilliseconds:first*.001f;
    if(!std::isfinite(first)||!std::isfinite(samples))return false;
    const float whole=std::floor(samples),rem=std::fmod(whole,32.f);
    float selected;
    if(macOrder)selected=(rem<16.f?whole:whole+32.f)-rem;
    else {selected=whole-rem;if(rem>=16.f)selected=selected+32.f;}
    return std::isfinite(std::round(selected));
}
bool peTimings(const PreparedMixedAmpState& s) noexcept {
    return timing(s.clean.outputTiming,false)&&timing(s.clean.polarityTiming,false)
        &&timing(s.lead.outputTiming,false)&&timing(s.lead.polarityTiming,false)
        &&timing(s.lead.fadeTiming,false);
}
bool finite(const D30Controls& c) noexcept {
    return std::isfinite(c.volume)&&std::isfinite(c.bass)&&std::isfinite(c.cut)&&std::isfinite(c.master);
}
bool finite(const LeadControls& c) noexcept {
    return std::isfinite(c.master)&&std::isfinite(c.presence)&&std::isfinite(c.bright)
        &&std::isfinite(c.shift)&&std::isfinite(c.gain)&&std::isfinite(c.bass)
        &&std::isfinite(c.middle)&&std::isfinite(c.treble)&&std::isfinite(c.volume)
        &&std::isfinite(c.internalContinuous)&&std::isfinite(c.internalBoolean);
}
bool peNode(const AmpParameterRamp& n,unsigned id) noexcept {
    return finite(n)&&n.mode==(id==23?1u:(id==15||id==16?2u:0u))
        &&n.steps==(id==3?256u:0u);
}
bool leadMasterNode(const AmpParameterRamp& n) noexcept {
    return finite(n)&&n.mode==0&&n.steps==96;
}
bool starOwner(const StarOwnerState& o) noexcept {
    for(unsigned i=0;i<8;++i){const auto mode=i==6?1u:0u;
        if(!finite(o.publicStar[i])||o.publicStar[i].mode!=mode||o.publicStar[i].steps!=0
           ||!finite(o.mono[i])||o.mono[i].mode!=mode||o.mono[i].steps!=(i==1?96u:0u))return false;}
    for(const auto& n:o.inner)if(!finite(n)||n.mode!=0||n.steps!=0)return false;
    for(unsigned i=0;i<2;++i)if(!finite(o.audio[i])||o.audio[i].mode!=(i==0?0u:2u)||o.audio[i].steps!=0)return false;
    return finite(o.nativeCurrent)&&std::isfinite(o.compensationLinear)
        &&finite(o.outputGain)&&finite(o.polarityGain)
        &&timing(o.outputTiming,true)&&timing(o.polarityTiming,true);
}
bool ring(const RingDelay128State& r) noexcept {
    return r.writeIndex<128&&finite(r.samples);
}
template<class Neural>bool neural(const Neural& n,unsigned used,unsigned hidden) noexcept {
    // Old recurrent scratch is overwritten: bias[0..95], then gate[96..127],
    // before the first scratch reads each layer/frame. Current/hidden ARE read.
    return finite(n.condition.targetScale,used)&&finite(n.condition.targetOffset,used)
        &&finite(n.condition.currentScale,used)&&finite(n.condition.currentOffset,used)
        &&finite(n.recurrent.hidden,hidden)&&finite(n.features)&&finite(n.hyperScratch);
}
bool neural(const LeadAlternateState& n) noexcept {
    return finite(n.recurrent.targetScale)&&finite(n.recurrent.targetBias)
        &&finite(n.recurrent.scale)&&finite(n.recurrent.bias)&&finite(n.recurrent.hidden)
        &&finite(n.features)&&finite(n.hyperScratch);
}
bool ready(const PreparedMixedAmpState& s) noexcept {
    if(!peTimings(s)||!starOwner(s.starOwner)||!finite(s.cleanControls)||!finite(s.leadControls)
       ||!leadMasterNode(s.leadMaster))return false;
    for(unsigned i=0;i<16;++i)if(!peNode(s.otherPublic[i],i<5?i:i+8))return false;
    const auto& c=s.clean;const auto& l=s.lead;const auto& r=s.router;
    if(!finite(c.controls)||!std::isfinite(c.compensationGain)||!finite(c.outputGain)||!finite(c.polarityGain)
       ||!finite(l.controls)||!finite(l.frontControls)||!finite(l.backControls)
       ||!finite(l.frontGain)||!finite(l.backPreGain)||!finite(l.backPostGain)
       ||!finite(l.shiftGain)||!finite(l.shiftPolarity)||!ring(l.alignment)
       ||l.currentPath>=2||l.requestedPath>=2||l.alignmentPath>=2)return false;
    for(unsigned i=0;i<2;++i)if(!finite(l.outputGain[i])||!finite(l.polarityGain[i])||!finite(l.pathFade[i]))return false;
    if(r.currentModel>=3||r.requestedModel>=3||r.pending>1)return false;
    for(unsigned i=0;i<3;++i)
        if(!ring(r.alignment[i])||!finite(r.modelFade[i])||!timing(r.fadeTiming[i],true))return false;
    return neural(c.neural,288,48)&&neural(s.starNeural,288,48)
        &&neural(l.front,192,32)&&neural(l.back,96,16)
        &&neural(l.alternateFront)&&neural(l.alternateBack);
}
void copyPe(const PreparedMixedAmpPeSlice& p,PreparedMixedAmpState& s) noexcept {
    std::memcpy(&s.clean,&p.clean,sizeof(s.clean));std::memcpy(&s.lead,&p.lead,sizeof(s.lead));
    std::memcpy(&s.otherPublic,&p.otherPublic,sizeof(s.otherPublic));
    std::memcpy(&s.leadMaster,&p.leadMaster,sizeof(s.leadMaster));
    std::memcpy(&s.cleanControls,&p.cleanControls,sizeof(s.cleanControls));
    std::memcpy(&s.leadControls,&p.leadControls,sizeof(s.leadControls));
}
bool deliverPe(unsigned id,float v,PreparedMixedAmpState& s) noexcept {
    switch(id){
        case 0:s.cleanControls.volume=v;break;case 1:s.cleanControls.bass=v;break;
        case 2:s.cleanControls.cut=v;break;case 3:s.cleanControls.master=v;break;
        case 4:setD30MonoOutputDecibels(v,s.clean);return finite(s.clean.outputGain);
        case 13:{if(!leadMasterNode(s.leadMaster))return false;
            setAmpParameterTarget(s.leadMaster,v);return finite(s.leadMaster);}
        case 14:s.leadControls.presence=v;break;case 15:s.leadControls.bright=v;break;
        case 16:s.leadControls.shift=v;break;case 17:s.leadControls.gain=v;break;
        case 18:s.leadControls.bass=v;break;case 19:s.leadControls.middle=v;break;
        case 20:s.leadControls.treble=v;break;case 21:s.leadControls.volume=v;break;
        case 22:setLeadMonoOutputDecibels(v,s.lead);
            return finite(s.lead.outputGain[0])&&finite(s.lead.outputGain[1]);
        case 23:return requestMacAmpModel(v,s.router);
        default:return false;
    }
    return true;
}
bool forcePe(unsigned slot,PreparedMixedAmpState& s) noexcept {
    auto& n=s.otherPublic[slot];const unsigned id=slot<5?slot:slot+8;
    if(!peNode(n,id))return false;
    float v;if(!resetAmpParameterToTarget(n,v))return false;
    return std::isfinite(v)&&deliverPe(id,v,s);
}
bool forcePublic(PreparedMixedAmpState& s) noexcept {
    for(unsigned slot=0;slot<5;++slot)if(!forcePe(slot,s))return false;
    if(!forceOwnerPublic8(s.starOwner))return false;
    for(unsigned slot=5;slot<15;++slot)if(!forcePe(slot,s))return false;
    return forcePe(15,s); // selector23 is only delivered AFTER the Router snap
}
bool finishPe(PreparedMixedAmpState& s) noexcept {
    if(!leadMasterNode(s.leadMaster))return false;
    float v;if(!resetAmpParameterToTarget(s.leadMaster,v)||!std::isfinite(v))return false;
    s.leadControls.master=v;
    setD30MonoControls(s.cleanControls,s.clean);setLeadMonoControls(s.leadControls,s.lead);
    if(!std::isfinite(s.clean.compensationGain)||!finite(s.lead.frontGain)
       ||!finite(s.lead.backPreGain)||!finite(s.lead.backPostGain)||!finite(s.lead.shiftGain))return false;
    updateD30Condition(s.clean.controls,d30ModelData(),s.clean.neural);
    const std::array<bool,3> categories{{bool(s.lead.categories[0]),bool(s.lead.categories[1]),bool(s.lead.categories[2])}};
    updateLeadFrontCondition(s.lead.frontControls,categories,s.lead.front);
    updateLeadBackCondition(s.lead.backControls,s.lead.back);
    updateLeadAlternateFrontCondition(s.lead.frontControls,categories,s.lead.alternateFront);
    updateLeadAlternateBackCondition(s.lead.backControls,s.lead.alternateBack);
    return true;
}
bool run(const PreparedMixedAmpPeSlice* pe,const PreparedMixedAmpPhysical24* values,
    const StarModelData& model,PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    if(!preflight(pe,values,model,state,work))return false;
    if(values&&!finite(*values))return false;
    std::memcpy(&work.staged,&state,sizeof(state));auto& s=work.staged;
    if(pe){copyPe(*pe,s);
        // Explicit fresh OWN storage policy, not a whole source constructor.
        std::memset(&s.starNeural,0,sizeof(s.starNeural));
        seedStarOwnerOperationalDefaults(s.starOwner);seedMacAmpRoutingOperationalFields(s.router);
    }
    if(!peTimings(s))return false; // never silently retime preserved PE fields
    if(values)for(unsigned id=0;id<24;++id)
        if(!setPreparedMixedAmpTarget(s,static_cast<AmpParameterId>(id),(*values)[id]))return false;
    if(!applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),model,s.starNeural)
       ||!snapStarGainsFromExistingNodeTargets(s.starOwner,internalRate)
       ||!snapMacAmpRoutingForPrepare(s.router,internalRate)
       ||!forcePublic(s)||!forceOwnerMono8(s.starOwner)
       ||!forceOwnerInner7(s.starOwner,model,s.starNeural)
       ||!forceOwnerOutputPolarity2(s.starOwner)||!finishPe(s)||!ready(s))return false;
    std::memcpy(&state,&s,sizeof(state));return true;
}
} // namespace

bool applyFreshPreparedMixedAmpLifecycle(const PreparedMixedAmpPeSlice& pe,
    const PreparedMixedAmpPhysical24& values,const StarModelData& model,
    PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    return run(&pe,&values,model,state,work);
}
bool applyWarmPreparedMixedAmpLifecycle(const StarModelData& model,
    PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    return run(nullptr,nullptr,model,state,work);
}
bool applyWarmPreparedMixedAmpLifecycle(const PreparedMixedAmpPhysical24& values,
    const StarModelData& model,PreparedMixedAmpState& state,PreparedMixedAmpWork& work) noexcept {
    return run(nullptr,&values,model,state,work);
}
} // namespace reloaded::dsp::amps::mac
