#include "RecoveredMacLeadPreparedOwner.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range{std::uintptr_t begin,end;};
bool range(const void* p,std::size_t bytes,Range& r) noexcept {
    const auto a=reinterpret_cast<std::uintptr_t>(p);
    if(!a||a>UINTPTR_MAX-bytes)return false;
    r={a,a+bytes};return true;
}
bool disjoint(LeadPreparedOwnerModels m,const LeadPreparedOwnerState& s,
    const LeadPreparedOwnerWork& w) noexcept {
    std::array<Range,6> r{};
    if(!range(&s,sizeof(s),r[0])||!range(&w,sizeof(w),r[1])
       ||!range(&m.front0,sizeof(m.front0),r[2])||!range(&m.back0,sizeof(m.back0),r[3])
       ||!range(&m.front1,sizeof(m.front1),r[4])||!range(&m.back1,sizeof(m.back1),r[5]))return false;
    for(unsigned i=0;i<r.size();++i)for(unsigned j=i+1;j<r.size();++j)
        if(r[i].begin<r[j].end&&r[j].begin<r[i].end)return false;
    return true;
}
template<class Callback>bool emit(StarParameter64& n,bool force,Callback callback) noexcept {
    if(!force&&!n.dirty)return true;
    float value;
    if(!(force?forceStarParameter64(n,value):advanceStarParameter64(n,value)))return false;
    return callback(value);
}
bool front0(LeadPreparedOwnerState& s,const LeadFrontModelData& model,bool force) noexcept {
    for(unsigned i=0;i<8;++i)
        if(!emit(s.controls.front[0][i],force,[&](float value) noexcept {
            return deliverLeadPath0FrontCurrent(i,value,s.front0);
        }))return false;
    if(!assembleLeadPath0FrontInputs(s.front0,model,s.path0.frontFrame))return false;
    for(float v:s.path0.frontFrame.inputs)if(!std::isfinite(v))return false;
    return updateLeadPath0FrontCondition(s.path0.frontFrame.inputs,model,s.path0.front);
}
bool back0(LeadPreparedOwnerState& s,const LeadBackModelData& model,bool force) noexcept {
    for(unsigned i=0;i<4;++i)
        if(!emit(s.controls.back[0][i],force,[&](float value) noexcept {
            return deliverLeadPath0BackCurrent(i,value,s.back0);
        }))return false;
    return updateLeadPath0BackCondition(s.back0.raw,model,s.path0.back);
}
bool front1(LeadPreparedOwnerState& s,const LeadAlternateFrontModelData& model,bool force) noexcept {
    for(unsigned i=0;i<8;++i)
        if(!emit(s.controls.front[1][i],force,[&](float value) noexcept {
            return deliverLeadPath1FrontCurrent(i,value,s.front1);
        }))return false;
    if(!assembleLeadPath1FrontInputs(s.front1,model,s.path1.frontFrame))return false;
    for(float v:s.path1.frontFrame.inputs)if(!std::isfinite(v))return false;
    return updateLeadPath1FrontCondition(s.path1.frontFrame.inputs,model,s.path1.front);
}
bool back1(LeadPreparedOwnerState& s,const LeadAlternateBackModelData& model,bool force) noexcept {
    for(unsigned i=0;i<4;++i)
        if(!emit(s.controls.back[1][i],force,[&](float value) noexcept {
            return deliverLeadPath1BackCurrent(i,value,s.back1);
        }))return false;
    return updateLeadPath1BackCondition(s.back1.raw,model,s.path1.back);
}
bool audio(LeadPreparedOwnerState& s,unsigned path,bool force) noexcept {
    auto& out=path==0?s.path0.outputGain:path==1?s.path1.outputGain:s.externalOutputGain;
    auto& polarity=path==0?s.path0.polarityGain:path==1?s.path1.polarityGain:s.externalPolarityGain;
    return emit(s.controls.audio[path][0],force,[&](float value) noexcept {
        return setMacGainDecibels(out,s.audioTiming[path][0],value)!=GainControlUpdate::rejected;
    })&&emit(s.controls.audio[path][1],force,[&](float value) noexcept {
        return setMacGainPolarity(polarity,s.audioTiming[path][1],value)!=GainControlUpdate::rejected;
    });
}
bool run(LeadPreparedOwnerModels m,LeadPreparedOwnerState& owner,LeadPreparedOwnerWork& work,bool force) noexcept {
    if(!disjoint(m,owner,work))return false;
    auto& s=work.staged;std::memcpy(&s,&owner,sizeof s);
    if(!(force?forceLeadExternal13(s.controls):advanceLeadExternal13(s.controls)))return false;
    if(!(force?forceLeadMono12(0,s.controls):advanceLeadMono12(0,s.controls))
       ||!front0(s,m.front0,force)||!back0(s,m.back0,force)||!audio(s,0,force))return false;
    if(!(force?forceLeadMono12(1,s.controls):advanceLeadMono12(1,s.controls))
       ||!front1(s,m.front1,force)||!back1(s,m.back1,force)||!audio(s,1,force)||!audio(s,2,force))return false;
    std::memcpy(&owner,&s,sizeof owner);return true;
}
}
bool advancePreparedLeadOwner32(LeadPreparedOwnerModels m,LeadPreparedOwnerState& s,
    LeadPreparedOwnerWork& w) noexcept{return run(m,s,w,false);}
bool forcePreparedLeadOwnerStages(LeadPreparedOwnerModels m,LeadPreparedOwnerState& s,
    LeadPreparedOwnerWork& w) noexcept{return run(m,s,w,true);}
} // namespace reloaded::dsp::amps::mac
