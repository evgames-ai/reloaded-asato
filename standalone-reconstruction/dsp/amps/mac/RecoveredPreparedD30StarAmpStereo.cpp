#include "RecoveredPreparedD30StarAmpStereo.hpp"
#include "RecoveredMacD30Model.hpp"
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
bool disjoint(float* left,float* right,const StarModelData& model,
    std::array<PreparedD30StarAmpState,2>& states,PreparedD30StarAmpStereoWork& work) noexcept {
    if((reinterpret_cast<std::uintptr_t>(left)|reinterpret_cast<std::uintptr_t>(right))&3u)return false;
    std::array<Span,10> r;
    if(!span(&states,sizeof(states),r[0])||!span(&work,sizeof(work),r[1])
       ||!span(left,128,r[2])||!span(right,128,r[3])||!span(&model,sizeof(model),r[4])
       ||!span(&macD30ModelData(),sizeof(D30ModelData),r[5])
       ||!span(&leadFrontModelData(),sizeof(LeadFrontModelData),r[6])
       ||!span(&leadBackModelData(),sizeof(LeadBackModelData),r[7])
       ||!span(&leadAlternateFrontModelData(),sizeof(LeadAlternateFrontModelData),r[8])
       ||!span(&leadAlternateBackModelData(),sizeof(LeadAlternateBackModelData),r[9]))return false;
    // Four writable spans, each versus later writable and every RO model.
    for(unsigned i=0;i<4;++i)for(unsigned j=i+1;j<r.size();++j)
        if(overlap(r[i],r[j]))return false;
    return true;
}
} // namespace

bool processPreparedD30StarAmpStereoBlock32(float* left,float* right,
    const StarModelData& model,std::array<PreparedD30StarAmpState,2>& states,
    PreparedD30StarAmpStereoWork& work) noexcept {
    if(!disjoint(left,right,model,states,work))return false;
    std::memcpy(&work.candidate,&states,sizeof(states));
    std::memcpy(work.audio[0].data(),left,128);std::memcpy(work.audio[1].data(),right,128);
    if(!processPreparedD30StarAmpBlock32(work.audio[0].data(),model,work.candidate[0],work.mono[0]))return false;
    if(!processPreparedD30StarAmpBlock32(work.audio[1].data(),model,work.candidate[1],work.mono[1]))return false;
    std::memcpy(&states,&work.candidate,sizeof(states));
    std::memcpy(left,work.audio[0].data(),128);std::memcpy(right,work.audio[1].data(),128);
    return true;
}
} // namespace reloaded::dsp::amps::mac
