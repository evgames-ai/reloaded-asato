#include "ColdProjection.hpp"
#include "CtorData.hpp"
#include <cstring>

namespace reloaded::dsp::experimental::mac_remaining_controls_v1 {
namespace {
void word(float& to,std::uint32_t bits) noexcept {std::memcpy(&to,&bits,4);}
template<std::size_t N>
void project(comp::PreworkRecords<N> records,const std::array<ctor_data::Words,N>& words) noexcept {
    for(unsigned i=0;i<N;++i) {
        auto& r=*records[i];const auto& w=words[i];
        r.mode=w.mode;word(r.requested,w.requested);r.dirty=true;
        r.transitionSamples=w.duration;r.remaining=w.remaining;
        word(r.increment,w.increment);word(r.current,w.current);
    }
}
}
bool projectLocalRemainingCtor(const ControlState& s) noexcept {
    if(!detail::admit(s))return false;
    const auto& p=s.graph.prework.common;
    project(p.afterModules8,ctor_data::afterModules);
    project(p.afterAuxiliary2,ctor_data::afterAuxiliary);
    project(p.final11,ctor_data::final);
    project(s.graph.prework.auxiliary.controls,ctor_data::auxiliary);
    for(unsigned i=0;i<5;++i) {
        p.f1.controls[i].transitionSamples=ctor_data::filterDurations[i];
        p.f2.controls[i].transitionSamples=ctor_data::filterDurations[i];
    }
    s.metadata.previousAnyEnabled=0;
    word(s.metadata.levelDb[1],0x3f800000u);
    return true;
}
} // namespace reloaded::dsp::experimental::mac_remaining_controls_v1
