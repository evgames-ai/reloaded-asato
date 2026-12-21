#include "RecoveredPreparedMixedAmpPairControl.hpp"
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
bool preflight(const PreparedMixedAmpPePair* pe,
    const PreparedMixedAmpPhysical24* values,const StarModelData& model,
    PreparedMixedAmpStatePair& state,PreparedMixedAmpPairControlCache& cache,
    PreparedMixedAmpStereoWork& work) noexcept {
    std::array<Span,11> r;unsigned count=9;
    if(!span(&state,r[0])||!span(&work,r[1])||!span(&cache,r[2])
       ||!span(&model,r[3])||!span(&d30ModelData(),r[4])
       ||!span(&leadFrontModelData(),r[5])||!span(&leadBackModelData(),r[6])
       ||!span(&leadAlternateFrontModelData(),r[7])
       ||!span(&leadAlternateBackModelData(),r[8]))return false;
    if(pe&&!span(pe,r[count++]))return false;
    if(values&&!span(values,r[count++]))return false;
    // Three writable spans versus later writables and every RO input/model.
    for(unsigned i=0;i<3;++i)for(unsigned j=i+1;j<count;++j)
        if(overlap(r[i],r[j]))return false;
    return true;
}
bool physical(const PreparedMixedAmpPhysical24& values) noexcept {
    for(float v:values)if(!std::isfinite(v))return false;
    return values[23]>=0.f&&values[23]<=2.f;
}
void accept(const PreparedMixedAmpPhysical24& values,
            PreparedMixedAmpPairControlCache& cache) noexcept {
    const bool valid=true;
    std::memcpy(&cache.physical,&values,sizeof(values));
    std::memcpy(&cache.valid,&valid,sizeof(valid));
}
bool lifecycle(const PreparedMixedAmpPePair* pe,
    const PreparedMixedAmpPhysical24* values,const StarModelData& model,
    PreparedMixedAmpStatePair& state,PreparedMixedAmpPairControlCache& cache,
    PreparedMixedAmpStereoWork& work) noexcept {
    if(!preflight(pe,values,model,state,cache,work)
       ||(values&&!physical(*values)))return false;
    std::memcpy(&work.candidate,&state,sizeof(state));
    for(unsigned channel=0;channel<2;++channel) {
        bool ok;
        if(pe)ok=applyFreshPreparedMixedAmpLifecycle((*pe)[channel],*values,
            model,work.candidate[channel],work.mono[channel]);
        else if(values)ok=applyWarmPreparedMixedAmpLifecycle(*values,
            model,work.candidate[channel],work.mono[channel]);
        else ok=applyWarmPreparedMixedAmpLifecycle(model,
            work.candidate[channel],work.mono[channel]);
        if(!ok)return false;
    }
    std::memcpy(&state,&work.candidate,sizeof(state));
    if(values)accept(*values,cache); // keep-targets never reads/writes cache
    return true;
}
} // namespace

bool applyFreshPreparedMixedAmpPairLifecycle(const PreparedMixedAmpPePair& pe,
    const PreparedMixedAmpPhysical24& values,const StarModelData& model,
    PreparedMixedAmpStatePair& state,PreparedMixedAmpPairControlCache& cache,
    PreparedMixedAmpStereoWork& work) noexcept {
    return lifecycle(&pe,&values,model,state,cache,work);
}
bool applyWarmPreparedMixedAmpPairLifecycle(const StarModelData& model,
    PreparedMixedAmpStatePair& state,PreparedMixedAmpPairControlCache& cache,
    PreparedMixedAmpStereoWork& work) noexcept {
    return lifecycle(nullptr,nullptr,model,state,cache,work);
}
bool applyWarmPreparedMixedAmpPairLifecycle(const PreparedMixedAmpPhysical24& values,
    const StarModelData& model,PreparedMixedAmpStatePair& state,
    PreparedMixedAmpPairControlCache& cache,PreparedMixedAmpStereoWork& work) noexcept {
    return lifecycle(nullptr,&values,model,state,cache,work);
}
bool setPreparedMixedAmpPairSnapshot(const PreparedMixedAmpPhysical24& values,
    const StarModelData& model,PreparedMixedAmpStatePair& state,
    PreparedMixedAmpPairControlCache& cache,PreparedMixedAmpStereoWork& work) noexcept {
    if(!preflight(nullptr,&values,model,state,cache,work)||!cache.valid
       ||!physical(cache.physical)||!physical(values))return false;
    bool changed=false;
    for(unsigned id=0;id<24;++id)changed=changed||(values[id]!=cache.physical[id]);
    if(changed) {
        std::memcpy(&work.candidate,&state,sizeof(state));
        for(unsigned channel=0;channel<2;++channel)for(unsigned id=0;id<24;++id)
            if(values[id]!=cache.physical[id]
               &&!setPreparedMixedAmpTarget(work.candidate[channel],
                   static_cast<AmpParameterId>(id),values[id]))return false;
        std::memcpy(&state,&work.candidate,sizeof(state));
    }
    accept(values,cache);return true;
}
} // namespace reloaded::dsp::amps::mac
