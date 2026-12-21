#include "RecoveredMacLeadOwnerControls.hpp"
#include <bit>
#include <cmath>
#include <cstring>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error RecoveredMacLeadOwnerControls requires Apple ARM64.
#endif
namespace reloaded::dsp::amps::mac {
namespace {
bool target(StarParameter64& node,float value) noexcept {
    return setStarParameter64Target(node,value);
}
bool fadeTarget(LeadPathSelectorControl& s,unsigned path,float value) noexcept {
    return setMacGainLinearTarget(s.fade[path],s.timing[path],value)!=GainControlUpdate::rejected;
}
bool select(LeadPathSelectorControl& s,float value) noexcept {
    std::int32_t incoming;
    asm("fcvtas %w0,%s1":"=r"(incoming):"w"(value));
    // Old transition is handled before the new request, even on duplicates.
    if(s.pending){
        if(s.current==1&&s.requested==0){s.current=0;if(!fadeTarget(s,0,1.f))return false;}
        else if(s.current==0&&s.requested==1){s.current=1;if(!fadeTarget(s,1,1.f))return false;}
        s.pending=0;
    }
    const std::int32_t desired=incoming>0?1:0;
    if(s.requested==desired)return true;
    s.requested=desired;
    if(desired==1&&s.current==0){if(!fadeTarget(s,0,0.f))return false;}
    else if(desired==0&&s.current==1){if(!fadeTarget(s,1,0.f))return false;}
    s.pending=1;
    return true;
}
float taper(float current) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    // Source normal3-point DATA: {0,.15},{.2,.2},{1,1}; all six words pinned
    // independently. Keep FMUL before FDIV; the upper segment is not reduced
    // to the mathematically equal identity, which can change float bits.
    constexpr float knee=std::bit_cast<float>(std::uint32_t(0x3e4ccccd));
    constexpr float low=std::bit_cast<float>(std::uint32_t(0x3e19999a));
    if(current>1.f)return 1.f;
    const float left=current<=knee?0.f:knee;
    const float right=current<=knee?knee:1.f;
    const float y=current<=knee?low:knee;
    const float width=right-left;
    const float height=right-y;
    const float delta=current-left;
    const float product=height*delta;
    const float ratio=product/width;
    return ratio+y;
}
bool external(LeadOwnerControlState& s,unsigned slot,float value) noexcept {
    if(slot==3)return select(s.selector,value);
    const unsigned mono=slot<3?slot:slot-1;
    const float delivered=slot==7?taper(value):value;
    if(!target(s.mono[0][mono],delivered)||!target(s.mono[1][mono],delivered))return false;
    if(slot==6)return target(s.audio[2][0],std::round(value)>0.f?-2.f:-5.f);
    return true;
}
StarParameter64& inner(LeadOwnerControlState& s,unsigned path,unsigned index) noexcept {
    if(index<8)return s.front[path][index];
    if(index<12)return s.back[path][index-8];
    return s.audio[path][index-12];
}
bool mono(LeadOwnerControlState& s,unsigned path,unsigned slot,float value) noexcept {
    constexpr unsigned destination[]{9,8,11,7,6,5,4,3,2,1,0,12};
    if(!target(inner(s,path,destination[slot]),value))return false;
    return slot!=10||target(s.back[path][2],value);
}
enum class Stage{external,mono};
bool tick(LeadOwnerControlState& state,Stage stage,unsigned path,bool force) noexcept {
    if(path>=2)return false;
    LeadOwnerControlState s;std::memcpy(&s,&state,sizeof s);
    const unsigned count=stage==Stage::external?13:12;
    for(unsigned i=0;i<count;++i){
        auto& node=stage==Stage::external?s.external[i]:s.mono[path][i];
        if(!force&&!node.dirty)continue;
        float value;
        if(!(force?forceStarParameter64(node,value):advanceStarParameter64(node,value)))return false;
        if(!(stage==Stage::external?external(s,i,value):mono(s,path,i,value)))return false;
    }
    std::memcpy(&state,&s,sizeof s);return true;
}
}
bool forwardLeadPublicCurrent(unsigned id,float value,LeadOwnerControlState& state) noexcept {
    if(id<13||id>22||!std::isfinite(value))return false;
    constexpr unsigned destination[]{0,1,5,6,7,8,9,10,11,12};
    // The leaf itself is atomic; only this one node can be written.
    return target(state.external[destination[id-13]],value);
}
bool deliverLeadExternalCurrent(unsigned slot,float value,LeadOwnerControlState& state) noexcept {
    if(slot>=13||!std::isfinite(value))return false;
    LeadOwnerControlState s;std::memcpy(&s,&state,sizeof s);
    if(!external(s,slot,value))return false;
    std::memcpy(&state,&s,sizeof s);return true;
}
bool deliverLeadMonoCurrent(unsigned path,unsigned slot,float value,LeadOwnerControlState& state) noexcept {
    if(path>=2||slot>=12||!std::isfinite(value))return false;
    LeadOwnerControlState s;std::memcpy(&s,&state,sizeof s);
    if(!mono(s,path,slot,value))return false;
    std::memcpy(&state,&s,sizeof s);return true;
}
bool advanceLeadExternal13(LeadOwnerControlState& s) noexcept{return tick(s,Stage::external,0,false);}
bool forceLeadExternal13(LeadOwnerControlState& s) noexcept{return tick(s,Stage::external,0,true);}
bool advanceLeadMono12(unsigned path,LeadOwnerControlState& s) noexcept{return tick(s,Stage::mono,path,false);}
bool forceLeadMono12(unsigned path,LeadOwnerControlState& s) noexcept{return tick(s,Stage::mono,path,true);}
} // namespace reloaded::dsp::amps::mac
