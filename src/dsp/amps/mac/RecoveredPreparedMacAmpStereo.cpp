#include "RecoveredPreparedMacAmpStereo.hpp"
#include "RecoveredMacD30Model.hpp"
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range {std::uintptr_t begin,end;};
bool range(const void* p,std::size_t n,Range& r) noexcept {
    const auto b=reinterpret_cast<std::uintptr_t>(p);if(!b||b>UINTPTR_MAX-n)return false;r={b,b+n};return true;
}
bool preflight(float* l,float* r,PreparedMacAmpModels m,const PreparedMacAmpStatePair& s,const PreparedMacAmpStereoWork& w) noexcept {
    if((reinterpret_cast<std::uintptr_t>(l)|reinterpret_cast<std::uintptr_t>(r))&3u)return false;
    std::array<Range,10> x{};
    if(!range(&s,sizeof s,x[0])||!range(&w,sizeof w,x[1])||!range(l,128,x[2])||!range(r,128,x[3])
        ||!range(&m.star,sizeof m.star,x[4])||!range(&macD30ModelData(),sizeof(D30ModelData),x[5])
        ||!range(&m.lead.front0,sizeof m.lead.front0,x[6])||!range(&m.lead.back0,sizeof m.lead.back0,x[7])
        ||!range(&m.lead.front1,sizeof m.lead.front1,x[8])||!range(&m.lead.back1,sizeof m.lead.back1,x[9]))return false;
    for(unsigned i=0;i<x.size();++i)for(unsigned j=i+1;j<x.size();++j)if(x[i].begin<x[j].end&&x[j].begin<x[i].end)return false;
    return true;
}
}
bool processPreparedMacAmpStereoBlock32(float* left,float* right,PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpStereoWork& w) noexcept {
    if(!preflight(left,right,m,s,w))return false;
    std::memcpy(&w.candidate,&s,sizeof s);std::memcpy(w.audio[0].data(),left,128);std::memcpy(w.audio[1].data(),right,128);
    if(!processPreparedMacAmpBlock32(w.audio[0].data(),m,w.candidate[0],w.mono[0])
        ||!processPreparedMacAmpBlock32(w.audio[1].data(),m,w.candidate[1],w.mono[1]))return false;
    std::memcpy(&s,&w.candidate,sizeof s);std::memcpy(left,w.audio[0].data(),128);std::memcpy(right,w.audio[1].data(),128);return true;
}
} // namespace reloaded::dsp::amps::mac
