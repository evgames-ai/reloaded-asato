#include "RecoveredPreparedD30StarAmpPairControl.hpp"
#include "RecoveredMacD30Model.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
struct Span {std::uintptr_t begin,end;};
template<class T>bool span(const T* p,Span& s) noexcept {
    const auto address=reinterpret_cast<std::uintptr_t>(p);
    if(!address||address%alignof(T)||address>UINTPTR_MAX-sizeof(T))return false;
    s={address,address+sizeof(T)};return true;
}
bool overlap(const Span& a,const Span& b) noexcept {
    return a.begin<b.end&&b.begin<a.end;
}
bool preflight(const PreparedD30StarAmpLeadPair* leadPair,
    const PreparedD30StarAmpPhysical24* values,const StarModelData& model,
    PreparedD30StarAmpStatePair& state,PreparedD30StarAmpPairControlCache& cache,
    PreparedD30StarAmpStereoWork& work) noexcept {
    std::array<Span,11> r;unsigned count=9;
    if(!span(&state,r[0])||!span(&work,r[1])||!span(&cache,r[2])
       ||!span(&model,r[3])||!span(&macD30ModelData(),r[4])
       ||!span(&leadFrontModelData(),r[5])||!span(&leadBackModelData(),r[6])
       ||!span(&leadAlternateFrontModelData(),r[7])
       ||!span(&leadAlternateBackModelData(),r[8]))return false;
    if(leadPair&&!span(leadPair,r[count++]))return false;
    if(values&&!span(values,r[count++]))return false;
    // Three writable spans versus later writables and every RO input/model.
    for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<count;++j)
        if(overlap(r[i],r[j]))return false;
    return true;
}
bool physical(const PreparedD30StarAmpPhysical24& values) noexcept {
    for(float v:values)if(!std::isfinite(v))return false;
    return true;
}
bool validCacheFlag(const PreparedD30StarAmpPairControlCache& cache) noexcept {
    static_assert(sizeof(bool)==1);
    unsigned char flag;std::memcpy(&flag,&cache.valid,sizeof(flag));
    return flag==1;
}
void accept(const PreparedD30StarAmpPhysical24& values,
            PreparedD30StarAmpPairControlCache& cache) noexcept {
    const bool valid=true;
    std::memcpy(&cache.physical,&values,sizeof(values));
    std::memcpy(&cache.valid,&valid,sizeof(valid));
}
bool lifecycle(const PreparedD30StarAmpLeadPair* leadPair,
    const PreparedD30StarAmpPhysical24* values,const StarModelData& model,
    PreparedD30StarAmpStatePair& state,PreparedD30StarAmpPairControlCache& cache,
    PreparedD30StarAmpStereoWork& work) noexcept {
    if(!preflight(leadPair,values,model,state,cache,work)
       ||(values&&!physical(*values)))return false;
    std::memcpy(&work.candidate,&state,sizeof(state));
    for(unsigned channel=0;channel<2;++channel) {
        bool ok;
        if(leadPair)ok=applyFreshPreparedD30StarAmpLifecycle((*leadPair)[channel],*values,
            model,work.candidate[channel],work.mono[channel]);
        else if(values)ok=applyWarmPreparedD30StarAmpLifecycle(*values,
            model,work.candidate[channel],work.mono[channel]);
        else ok=applyWarmPreparedD30StarAmpLifecycle(model,
            work.candidate[channel],work.mono[channel]);
        if(!ok)return false;
    }
    std::memcpy(&state,&work.candidate,sizeof(state));
    if(values)accept(*values,cache); // keep-targets never reads/writes cache
    return true;
}
} // namespace

bool applyFreshPreparedD30StarAmpPairLifecycle(const PreparedD30StarAmpLeadPair& leadPair,
    const PreparedD30StarAmpPhysical24& values,const StarModelData& model,
    PreparedD30StarAmpStatePair& state,PreparedD30StarAmpPairControlCache& cache,
    PreparedD30StarAmpStereoWork& work) noexcept {
    return lifecycle(&leadPair,&values,model,state,cache,work);
}
bool applyWarmPreparedD30StarAmpPairLifecycle(const StarModelData& model,
    PreparedD30StarAmpStatePair& state,PreparedD30StarAmpPairControlCache& cache,
    PreparedD30StarAmpStereoWork& work) noexcept {
    return lifecycle(nullptr,nullptr,model,state,cache,work);
}
bool applyWarmPreparedD30StarAmpPairLifecycle(const PreparedD30StarAmpPhysical24& values,
    const StarModelData& model,PreparedD30StarAmpStatePair& state,
    PreparedD30StarAmpPairControlCache& cache,PreparedD30StarAmpStereoWork& work) noexcept {
    return lifecycle(nullptr,&values,model,state,cache,work);
}
bool setPreparedD30StarAmpPairSnapshot(const PreparedD30StarAmpPhysical24& values,
    const StarModelData& model,PreparedD30StarAmpStatePair& state,
    PreparedD30StarAmpPairControlCache& cache,PreparedD30StarAmpStereoWork& work) noexcept {
    if(!preflight(nullptr,&values,model,state,cache,work)||!validCacheFlag(cache)
       ||!physical(cache.physical)||!physical(values))return false;
    bool changed=false;
    for(unsigned id=0;id<24;++id)changed=changed||(values[id]!=cache.physical[id]);
    if(changed) {
        std::memcpy(&work.candidate,&state,sizeof(state));
        for(unsigned channel=0;channel<2;++channel)for(unsigned id=0;id<24;++id)
            if(values[id]!=cache.physical[id]
               &&!setPreparedD30StarAmpTarget(work.candidate[channel],
                   static_cast<AmpParameterId>(id),values[id]))return false;
        std::memcpy(&state,&work.candidate,sizeof(state));
    }
    accept(values,cache);return true;
}
} // namespace reloaded::dsp::amps::mac
