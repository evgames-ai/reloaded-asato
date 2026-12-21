#include "ColdProjection.hpp"
#include <cstring>
#include <limits>

namespace reloaded::dsp::experimental::mac_common_controls_v1 {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
constexpr std::array<std::uint32_t,31> modes{
    2,1,1,2,1,1,1,0,0,0,0,2,2,2,1,1,1,0,0,0,0,2,2,2,0,2,0,0,0,0,1};
// Source immediate requested stores and the five captured literal packs
// independently agree on these current bits. Increment is positive zero.
constexpr std::array<std::uint32_t,31> values{
    0,0,0,0x3f800000u,0,0,0,0,0,0,0,0,0,0x3f800000u,0,0,
    0,0,0,0,0,0,0,0,0xc0c00000u,0,0xc0c00000u,0x40a00000u,
    0x42a00000u,0x457a0000u,0x3f800000u};
struct Admission {
    std::array<cab::AddressSpan,41> spans;
    unsigned size=0;
    bool add(const void* pointer,std::size_t bytes,std::size_t alignment) noexcept {
        if(size==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(pointer)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(pointer,bytes,span))return false;
        for(unsigned i=0;i<size;++i)if(cab::overlap(span,spans[i]))return false;
        spans[size++]=span;return true;
    }
    template<class T>bool object(const T& value) noexcept {
        return add(&value,sizeof(value),alignof(T));
    }
};
} // namespace

bool projectLocalCommonCtor(const CommonControlState& state) noexcept {
    const auto& common=state.graph.prework.common;
    const auto records=common.first31;
    Admission a;
    if(!a.object(state)||!a.object(state.graph)||!a.object(state.graph.prework)
       ||!a.object(common)
       ||!a.add(records.data(),31*sizeof(cab::ScalarRecord*),alignof(cab::ScalarRecord*))
       ||!a.object(state.selectionToggle)||!a.object(state.selectionChoices)
       ||!a.object(state.liveSendSelector)||!a.object(state.cachedSendSelector)
       ||!a.object(state.periodicCounter))return false;
    for(const auto* record:records)
        if(!a.add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))return false;
    constexpr std::uint32_t zero=0;
    for(unsigned i=0;i<31;++i) {
        auto& r=*records[i];r.mode=modes[i];
        std::memcpy(&r.requested,&values[i],sizeof(float));
        r.dirty=true;r.transitionSamples=0;r.remaining=0;
        std::memcpy(&r.increment,&zero,sizeof(float));
        std::memcpy(&r.current,&values[i],sizeof(float));
    }
    state.selectionToggle=0;state.selectionChoices={0,0};state.liveSendSelector=0;
    return true;
}
} // namespace reloaded::dsp::experimental::mac_common_controls_v1
