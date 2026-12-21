#include "RecoveredPreparedMacAmp.hpp"
#include "RecoveredMacD30ColdOwner.hpp"
#include "RecoveredMacD30Lifecycle.hpp"
#include "RecoveredMacD30Model.hpp"
#include "RecoveredMacStarLifecycle.hpp"
#include "RecoveredMacStarActive.hpp"
#include "RecoveredMacLeadColdOwner.hpp"
#include "RecoveredMacLeadPrepareEffects.hpp"
#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include "RecoveredMacMonoGain.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
using State=PreparedMacAmpState;using Work=PreparedMacAmpWork;using Models=PreparedMacAmpModels;
struct Range {std::uintptr_t begin,end;};
bool range(const void* p,std::size_t n,Range& r) noexcept {
    const auto b=reinterpret_cast<std::uintptr_t>(p);if(!b||b>UINTPTR_MAX-n)return false;r={b,b+n};return true;
}
bool preflight(Models m,const State& s,const Work& w,const float* audio=nullptr,const PreparedMacAmpPhysical24* values=nullptr) noexcept {
    std::array<Range,10> r{};unsigned n=8;
    if(!range(&s,sizeof s,r[0])||!range(&w,sizeof w,r[1])||!range(&m.star,sizeof m.star,r[2])
        ||!range(&macD30ModelData(),sizeof(D30ModelData),r[3])||!range(&m.lead.front0,sizeof m.lead.front0,r[4])
        ||!range(&m.lead.back0,sizeof m.lead.back0,r[5])||!range(&m.lead.front1,sizeof m.lead.front1,r[6])
        ||!range(&m.lead.back1,sizeof m.lead.back1,r[7]))return false;
    if(audio&&((reinterpret_cast<std::uintptr_t>(audio)&3u)||!range(audio,128,r[n++])))return false;
    if(values&&!range(values,sizeof(*values),r[n++]))return false;
    for(unsigned i=0;i<n;++i)for(unsigned j=i+1;j<n;++j)if(r[i].begin<r[j].end&&r[j].begin<r[i].end)return false;
    return true;
}
template<class Values>bool finite(const Values& a,std::size_t count) noexcept {for(std::size_t i=0;i<count;++i)if(!std::isfinite(a[i]))return false;return true;}
template<std::size_t N>bool finite(const std::array<float,N>& a) noexcept {return finite(a,N);}
bool finite(const GainState& g) noexcept {return std::isfinite(g.current)&&std::isfinite(g.target)&&std::isfinite(g.remainingSamples);}
bool finite(const StarParameter64& n) noexcept {return std::isfinite(n.target)&&std::isfinite(n.current)&&std::isfinite(n.increment);}
unsigned publicMode(unsigned id) noexcept {return id==23?1u:(id==15||id==16?2u:0u);}
bool publicNode(const StarParameter64& n,unsigned id) noexcept {return finite(n)&&n.mode==publicMode(id)&&n.steps==0;}
bool clock(const GainTiming& t) noexcept {
    if(t.sampleRate!=48000.f||!std::isfinite(t.smoothingMilliseconds))return false;
    const float rate=t.sampleRate*.001f,samples=rate*t.smoothingMilliseconds;
    if(!std::isfinite(rate)||!std::isfinite(samples))return false;
    const float whole=std::floor(samples),rem=std::fmod(whole,32.f);
    return std::isfinite(std::round((rem<16.f?whole:whole+32.f)-rem));
}
bool clocks(const State& s) noexcept {
    if(!clock(s.d30Owner.outputTiming)||!clock(s.d30Owner.polarityTiming)||!clock(s.starOwner.outputTiming)||!clock(s.starOwner.polarityTiming))return false;
    for(const auto& pair:s.lead.owner.audioTiming)for(const auto& t:pair)if(!clock(t))return false;
    for(const auto& t:s.lead.owner.controls.selector.timing)if(!clock(t))return false;
    for(const auto& t:s.router.fadeTiming)if(!clock(t))return false;return true;
}
bool ring(const RingDelay128State& r) noexcept {return r.writeIndex<128&&finite(r.samples);}
bool scalarState(const State& s) noexcept {
    if(!clocks(s))return false;
    for(unsigned i=0;i<11;++i)if(!publicNode(s.otherPublic[i],i+13))return false;
    for(const auto* g:{&s.d30Owner.outputGain,&s.d30Owner.polarityGain,&s.starOwner.outputGain,&s.starOwner.polarityGain,
        &s.lead.owner.path0.outputGain,&s.lead.owner.path0.polarityGain,&s.lead.owner.path1.outputGain,&s.lead.owner.path1.polarityGain,
        &s.lead.owner.externalOutputGain,&s.lead.owner.externalPolarityGain})if(!finite(*g))return false;
    const auto& l=s.lead;const auto& o=l.owner;const auto& sel=o.controls.selector;
    if(!ring(l.alignment)||l.delayedBranch>=2)return false;
    for(const auto& g:sel.fade)if(!finite(g))return false;
    if(!finite(o.front0.raw)||!finite(o.back0.raw)||!finite(o.front1.raw)||!finite(o.back1.raw))return false;
    for(float f:{o.front0.postGain,o.back0.preGain,o.back0.postGain,o.front1.postGain,o.back1.preGain,o.back1.postGain,
        o.levels0.inputLinear,o.levels0.outputLinear,o.levels1.inputLinear,o.levels1.outputLinear})if(!std::isfinite(f))return false;
    const auto& r=s.router;if(r.currentModel>=3||r.requestedModel>=3||r.pending>1)return false;
    for(unsigned i=0;i<3;++i)if(!ring(r.alignment[i])||!finite(r.modelFade[i]))return false;return true;
}
template<class Neural>bool targets0(const Neural& n,unsigned used) noexcept {
    return finite(n.condition.targetScale,used)&&finite(n.condition.targetOffset,used)&&finite(n.features)&&finite(n.hyperScratch);
}
bool targets1(const LeadAlternateState& n) noexcept {return finite(n.recurrent.targetScale)&&finite(n.recurrent.targetBias)&&finite(n.features)&&finite(n.hyperScratch);}
bool targets(const State& s) noexcept {
    return targets0(s.d30Neural,288)&&targets0(s.starNeural,288)&&targets0(s.lead.owner.path0.front,192)&&targets0(s.lead.owner.path0.back,96)
        &&targets1(s.lead.owner.path1.front)&&targets1(s.lead.owner.path1.back);
}
template<class Neural>bool current0(const Neural& n,unsigned used,unsigned hidden) noexcept {
    return finite(n.condition.currentScale,used)&&finite(n.condition.currentOffset,used)&&finite(n.recurrent.hidden,hidden);
}
bool current1(const LeadAlternateState& n) noexcept {return finite(n.recurrent.scale)&&finite(n.recurrent.bias)&&finite(n.recurrent.hidden);}
bool selected(const State& s,unsigned amp) noexcept {
    if(amp==0)return current0(s.d30Neural,288,48);
    if(amp==1)return current0(s.starNeural,288,48);
    const auto& o=s.lead.owner;const auto p=o.controls.selector.current;
    return p==0?current0(o.path0.front,192,32)&&current0(o.path0.back,96,16):p!=1||(current1(o.path1.front)&&current1(o.path1.back));
}
bool allCurrents(const State& s) noexcept {
    const auto& o=s.lead.owner;
    return selected(s,0)&&selected(s,1)&&current0(o.path0.front,192,32)&&current0(o.path0.back,96,16)&&current1(o.path1.front)&&current1(o.path1.back);
}
bool written(const State& s,unsigned amp,std::int32_t path) noexcept {
    if(amp==0)return selected(s,0)&&finite(s.d30Neural.recurrent.scratch);
    if(amp==1)return selected(s,1)&&finite(s.starNeural.recurrent.scratch);
    const auto& o=s.lead.owner;
    if(path==0)return current0(o.path0.front,192,32)&&current0(o.path0.back,96,16)
        &&finite(o.path0.front.recurrent.scratch)&&finite(o.path0.back.recurrent.scratch);
    if(path==1)return current1(o.path1.front)&&current1(o.path1.back)&&finite(o.path1.frontScratch)&&finite(o.path1.backScratch);
    return true;
}
bool deliver(unsigned id,float v,State& s) noexcept {
    return id==23?requestMacAmpModel(v,s.router):forwardLeadPublicCurrent(id,v,s.lead.owner.controls);
}
bool publicPass(State& s,bool force) noexcept {
    if(!(force?forceOwnerPublic5(s.d30Owner):advanceOwnerPublic32(s.d30Owner))
       ||!(force?forceOwnerPublic8(s.starOwner):advanceOwnerPublic32(s.starOwner)))return false;
    for(unsigned id=13;id<24;++id){auto& n=s.otherPublic[id-13];if(!publicNode(n,id))return false;
        if(!force&&!n.dirty)continue;
        float v;if(!(force?forceStarParameter64(n,v):advanceStarParameter64(n,v))||!deliver(id,v,s))return false;
    }return true;
}
bool downstream(Models m,State& s,Work& w,bool force) noexcept {
    if(force){
        if(!forceOwnerMono5(s.d30Owner)||!forceOwnerInner4(s.d30Owner,macD30ModelData(),s.d30Neural)||!forceOwnerOutputPolarity2(s.d30Owner)
            ||!forceOwnerMono8(s.starOwner)||!forceOwnerInner7(s.starOwner,m.star,s.starNeural)||!forceOwnerOutputPolarity2(s.starOwner))return false;
    }else if(!advanceOwnerDownstream32(s.d30Owner,macD30ModelData(),s.d30Neural)||!advanceOwnerDownstream32(s.starOwner,m.star,s.starNeural))return false;
    return force?forcePreparedLeadOwnerStages(m.lead,s.lead.owner,w.leadControl):advancePreparedLeadOwner32(m.lead,s.lead.owner,w.leadControl);
}
void cold(State& s) noexcept {
    // Explicit fresh OWN storage policy. These zero fills are not a claim
    // about unmodeled bytes of the complete Source constructor.
    std::memset(&s.d30Neural,0,sizeof s.d30Neural);std::memset(&s.starNeural,0,sizeof s.starNeural);
    std::memset(&s.lead.owner.path0,0,sizeof s.lead.owner.path0);std::memset(&s.lead.owner.path1,0,sizeof s.lead.owner.path1);
    seedD30OwnerOperationalDefaults(s.d30Owner);seedStarOwnerOperationalDefaults(s.starOwner);
    seedLeadOwnerOperationalDefaults(s.lead);seedMacAmpRoutingOperationalFields(s.router);
    constexpr std::uint32_t values[]{0x3e99999a,0x3f000000,0x3f800000,0,0x3f000000,0x3f000000,0x3f000000,0x3f000000,0x3f000000,0,0};
    for(unsigned i=0;i<11;++i){auto& n=s.otherPublic[i];n.mode=publicMode(i+13);n.dirty=1;n.steps=n.remaining=0;
        std::memcpy(&n.target,&values[i],4);std::memcpy(&n.current,&values[i],4);n.increment=0.f;}
}
bool lifecycle(bool fresh,const PreparedMacAmpPhysical24* values,Models m,State& state,Work& work) noexcept {
    if(!preflight(m,state,work,nullptr,values)||(values&&!finite(*values)))return false;
    std::memcpy(&work.staged,&state,sizeof state);auto& s=work.staged;
    if(fresh)cold(s);
    if(values)for(unsigned id=0;id<24;++id)if(!setPreparedMacAmpTarget(s,static_cast<AmpParameterId>(id),(*values)[id]))return false;
    if(!applyD30NeuralPrepareEffect(s.d30Owner.nativeCurrent.data(),macD30ModelData(),s.d30Neural)||!snapD30GainsFromExistingNodeTargets(s.d30Owner,48000.f)
        ||!applyStarNeuralPrepareEffect(s.starOwner.nativeCurrent.data(),m.star,s.starNeural)||!snapStarGainsFromExistingNodeTargets(s.starOwner,48000.f)
        ||!applyLeadPrepareEffect(48000.f,m.lead,s.lead,work.leadAudio)||!snapLeadExternalGainsForPrepare(48000.f,s.lead,work.leadAudio)
        ||!snapMacAmpRoutingForPrepare(s.router,48000.f)||!publicPass(s,true)||!downstream(m,s,work,true)
        ||!scalarState(s)||!targets(s)||!allCurrents(s))return false;
    std::memcpy(&state,&s,sizeof state);return true;
}
bool body(unsigned amp,std::array<float,32>& a,Models m,State& s,Work& w) noexcept {
    if(amp==0){auto& o=s.d30Owner;return processD30ActiveBlock32(a.data(),a.data(),o.nativeCurrent,o.levels,macD30ModelData(),s.d30Neural,o.outputGain,o.polarityGain);}
    if(amp==1){auto& o=s.starOwner;return processStarActiveBlock32(a.data(),a.data(),o.nativeCurrent,o.compensationLinear,m.star,s.starNeural,o.outputGain,o.polarityGain);}
    return processPreparedLeadMixerBlock32(a.data(),a.data(),m.lead,s.lead,w.leadAudio);
}
bool route(Models m,State& s,Work& w) noexcept {
    auto& r=s.router;
    for(unsigned i=0;i<3;++i){std::memcpy(w.branches[i].data(),w.audio.data(),128);processRingDelayBlock32(w.branches[i].data(),r.alignment[i]);}
    if(!body(r.currentModel,w.branches[r.currentModel],m,s,w))return false;
    for(unsigned i=0;i<3;++i)processMonoGainBlock32(w.branches[i].data(),r.modelFade[i]);
    for(unsigned i=0;i<32;++i){float sum=0.f;sum=sum+w.branches[0][i];sum=sum+w.branches[1][i];sum=sum+w.branches[2][i];w.audio[i]=sum;}
    constexpr float epsilon=0x1.4f8b58p-17f;
    const auto& old=r.modelFade[r.currentModel];
    if(r.currentModel!=r.requestedModel&&(std::fabs(old.target-old.current)<=epsilon||old.remainingSamples<=0.f)){
        r.currentModel=r.requestedModel;r.pending=0;
        if(setMacGainLinearTarget(r.modelFade[r.currentModel],r.fadeTiming[r.currentModel],1.f)==GainControlUpdate::rejected)return false;
    }return true;
}
} // namespace
bool setPreparedMacAmpTarget(State& s,AmpParameterId parameter,float value) noexcept {
    const auto id=static_cast<unsigned>(parameter);if(id>=24||!std::isfinite(value))return false;
    if(id<5)return setPublicNativePhysicalTarget(s.d30Owner,id,value);
    if(id<13)return setPublicNativePhysicalTarget(s.starOwner,id,value);
    auto& n=s.otherPublic[id-13];return publicNode(n,id)&&setStarParameter64Target(n,value);
}
bool applyFreshPreparedMacAmpLifecycle(const PreparedMacAmpPhysical24& v,Models m,State& s,Work& w) noexcept {return lifecycle(true,&v,m,s,w);}
bool applyWarmPreparedMacAmpLifecycle(Models m,State& s,Work& w) noexcept {return lifecycle(false,nullptr,m,s,w);}
bool applyWarmPreparedMacAmpLifecycle(const PreparedMacAmpPhysical24& v,Models m,State& s,Work& w) noexcept {return lifecycle(false,&v,m,s,w);}
bool processPreparedMacAmpBlock32(float* audio,Models m,State& state,Work& work) noexcept {
    if(!audio||!preflight(m,state,work,audio)||!finite(audio,32))return false;
    std::memcpy(&work.staged,&state,sizeof state);std::memcpy(work.audio.data(),audio,128);auto& s=work.staged;
    if(!scalarState(s)||!publicPass(s,false)||!downstream(m,s,work,false)||!scalarState(s)||!targets(s))return false;
    const auto amp=s.router.currentModel;const auto path=s.lead.owner.controls.selector.current;
    if(!selected(s,amp)||!route(m,s,work)||!finite(work.audio)||!scalarState(s)||!targets(s))return false;
    // Check the body that actually ran, not the post-tail incoming model/path.
    if(!written(s,amp,path))return false;
    std::memcpy(&state,&s,sizeof state);std::memcpy(audio,work.audio.data(),128);return true;
}
} // namespace reloaded::dsp::amps::mac
