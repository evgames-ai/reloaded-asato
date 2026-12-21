#include "RecoveredPreparedMacAmpPairControl.hpp"
#include "RecoveredMacD30Model.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Range {std::uintptr_t begin,end;};
template<class T>bool range(const T* p,Range& r) noexcept {
    const auto b=reinterpret_cast<std::uintptr_t>(p);if(!b||b%alignof(T)||b>UINTPTR_MAX-sizeof(T))return false;r={b,b+sizeof(T)};return true;
}
bool preflight(const PreparedMacAmpPhysical24* values,PreparedMacAmpModels m,
    const PreparedMacAmpStatePair& s,const PreparedMacAmpPairControlCache& c,const PreparedMacAmpStereoWork& w) noexcept {
    std::array<Range,10> x{};unsigned n=9;
    if(!range(&s,x[0])||!range(&w,x[1])||!range(&c,x[2])||!range(&m.star,x[3])||!range(&macD30ModelData(),x[4])
        ||!range(&m.lead.front0,x[5])||!range(&m.lead.back0,x[6])||!range(&m.lead.front1,x[7])||!range(&m.lead.back1,x[8]))return false;
    if(values&&!range(values,x[n++]))return false;
    for(unsigned i=0;i<n;++i)for(unsigned j=i+1;j<n;++j)if(x[i].begin<x[j].end&&x[j].begin<x[i].end)return false;return true;
}
bool physical(const PreparedMacAmpPhysical24& v) noexcept {for(float x:v)if(!std::isfinite(x))return false;return true;}
bool flag(const PreparedMacAmpPairControlCache& c) noexcept {unsigned char value;std::memcpy(&value,&c.valid,1);return value==1;}
void accept(const PreparedMacAmpPhysical24& v,PreparedMacAmpPairControlCache& c) noexcept {
    const bool yes=true;std::memcpy(&c.physical,&v,sizeof v);std::memcpy(&c.valid,&yes,1);
}
bool lifecycle(bool fresh,const PreparedMacAmpPhysical24* values,PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpPairControlCache& c,PreparedMacAmpStereoWork& w) noexcept {
    if(!preflight(values,m,s,c,w)||(values&&!physical(*values)))return false;
    std::memcpy(&w.candidate,&s,sizeof s);
    for(unsigned channel=0;channel<2;++channel){
        const bool ok=fresh?applyFreshPreparedMacAmpLifecycle(*values,m,w.candidate[channel],w.mono[channel]):values?
            applyWarmPreparedMacAmpLifecycle(*values,m,w.candidate[channel],w.mono[channel]):applyWarmPreparedMacAmpLifecycle(m,w.candidate[channel],w.mono[channel]);
        if(!ok)return false;
    }
    std::memcpy(&s,&w.candidate,sizeof s);if(values)accept(*values,c);return true;
}
}
bool applyFreshPreparedMacAmpPairLifecycle(const PreparedMacAmpPhysical24& v,PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpPairControlCache& c,PreparedMacAmpStereoWork& w) noexcept {return lifecycle(true,&v,m,s,c,w);}
bool applyWarmPreparedMacAmpPairLifecycle(PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpPairControlCache& c,PreparedMacAmpStereoWork& w) noexcept {return lifecycle(false,nullptr,m,s,c,w);}
bool applyWarmPreparedMacAmpPairLifecycle(const PreparedMacAmpPhysical24& v,PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpPairControlCache& c,PreparedMacAmpStereoWork& w) noexcept {return lifecycle(false,&v,m,s,c,w);}
bool setPreparedMacAmpPairSnapshot(const PreparedMacAmpPhysical24& v,PreparedMacAmpModels m,
    PreparedMacAmpStatePair& s,PreparedMacAmpPairControlCache& c,PreparedMacAmpStereoWork& w) noexcept {
    if(!preflight(&v,m,s,c,w)||!flag(c)||!physical(c.physical)||!physical(v))return false;
    bool changed=false;for(unsigned id=0;id<24;++id)changed=changed||(v[id]!=c.physical[id]);
    if(changed){std::memcpy(&w.candidate,&s,sizeof s);
        for(unsigned channel=0;channel<2;++channel)for(unsigned id=0;id<24;++id)
            if(v[id]!=c.physical[id]&&!setPreparedMacAmpTarget(w.candidate[channel],static_cast<AmpParameterId>(id),v[id]))return false;
        std::memcpy(&s,&w.candidate,sizeof s);
    }
    accept(v,c);return true;
}
} // namespace reloaded::dsp::amps::mac
