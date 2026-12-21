#include "Prework.hpp"
#include <cstring>
#include <limits>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559);
static_assert(sizeof(std::uint32_t)==4);

// Eight administrative spans (view/providers/dispatch/math/four tables), six
// active filter-view/pair/network spans and52 existing record spans. This is
// OWN object-shape admission, not the recovered0x40 record layout or VM proof.
struct Admission {
    std::array<cab::AddressSpan,66> spans;
    std::size_t size=0;
    bool add(const void* address,std::size_t bytes,std::size_t alignment) noexcept {
        if(size==spans.size()
           ||(reinterpret_cast<std::uintptr_t>(address)&(alignment-1u)))return false;
        cab::AddressSpan span;
        if(!cab::addressSpan(address,bytes,span))return false;
        for(std::size_t i=0;i<size;++i)if(cab::overlap(span,spans[i]))return false;
        spans[size++]=span;return true;
    }
    template<class T>bool object(const T& value) noexcept {
        return add(&value,sizeof(value),alignof(T));
    }
};

template<std::size_t N>
bool table(Admission& admission,PreworkRecords<N> records) noexcept {
    return admission.add(records.data(),N*sizeof(cab::ScalarRecord*),
                         alignof(cab::ScalarRecord*));
}
template<std::size_t N>
bool owners(Admission& admission,PreworkRecords<N> records) noexcept {
    for(auto* record:records)
        if(!admission.add(record,sizeof(cab::ScalarRecord),alignof(cab::ScalarRecord)))
            return false;
    return true;
}
bool structuralAdmission(const PreworkState& state,const PreworkProviders& providers,
                         const prep::FilterDispatch& dispatch,
                         const init::FilterUpdateMath& math) noexcept {
    for(const auto& provider:providers.modules)if(!provider.call)return false;
    if(!providers.auxiliary.call)return false;
    Admission a;
    if(!a.object(state)||!a.object(providers)||!a.object(dispatch)||!a.object(math)
       ||!table(a,state.first31)||!table(a,state.afterModules8)
       ||!table(a,state.afterAuxiliary2)||!table(a,state.final11)
       ||!a.object(state.f2)||!a.object(state.f2.pair)||!a.object(state.f2.pair.network)
       ||!a.object(state.f1)||!a.object(state.f1.pair)||!a.object(state.f1.pair.network))
        return false;
    // Only pointer values/object extents, not callback/target/context contents,
    // are inspected here. A null callback's other fields remain unread.
    return owners(a,state.first31)&&owners(a,state.afterModules8)
        &&owners(a,state.afterAuxiliary2)&&owners(a,state.final11);
}

template<std::size_t N>
bool stepRecords(PreworkRecords<N> records,std::uint32_t forceWord) noexcept {
    for(auto* record:records)if(!stepScalarRecord(*record,forceWord))return false;
    return true;
}
bool invoke(const PreworkProvider& provider,std::uint32_t forceWord) noexcept {
    return provider.call(provider.context,forceWord);
}
} // namespace

bool stepScalarRecord(cab::ScalarRecord& record,std::uint32_t forceWord) noexcept {
    // Reload after every preceding OWN call; do not snapshot52 callbacks,
    // targets or contexts. Later callbacks may have been replaced.
    const auto callback=record.callback;
    if(!callback)return true;
    const bool forced=(forceWord&1u)!=0;
    bool snap=forced;
    std::uint32_t remaining=0;
    if(!forced) {
        if(!record.dirty)return true;
        snap=record.mode!=0;
        if(!snap) {remaining=record.remaining;snap=remaining==0;}
    }
    float value;
    if(snap) {
        std::uint32_t requestedBits;
        std::memcpy(&requestedBits,&record.requested,sizeof(requestedBits));
        std::memcpy(&record.current,&requestedBits,sizeof(requestedBits));
        record.dirty=false;record.remaining=0;
        std::memcpy(&value,&requestedBits,sizeof(value));
    } else {
        // Only this reached arithmetic arm admits finite operands/results.
        // Do not consume requested/context, clear dirty or snap count1.
        const float current=record.current,increment=record.increment;
        if(!cab::finite(current)||!cab::finite(increment))return false;
        value=cab::add(current,increment);
        if(!cab::finite(value))return false;
        record.current=value;record.remaining=remaining-1u;
    }
    void* context=record.context; // Actual fresh load AFTER prefix writes.
    const auto support=record.supportProbe;
    callback(context,value);
    return !support||support(context);
}

bool forceScalarRecord(cab::ScalarRecord& record) noexcept {
    // Literal1 takes null/snap; an executed OWN adapter can still latch false.
    return stepScalarRecord(record,1u);
}

bool prework(const PreworkState& state,const PreworkProviders& providers,
             std::uint32_t forceWord,const prep::FilterDispatch& dispatch,
             const init::FilterUpdateMath& math) noexcept {
    if(!structuralAdmission(state,providers,dispatch,math))return false;
    if(!stepRecords(state.first31,forceWord))return false;
    for(const auto& provider:providers.modules)if(!invoke(provider,forceWord))return false;
    if(!stepRecords(state.afterModules8,forceWord))return false;
    if(!invoke(providers.auxiliary,forceWord))return false;
    if(!stepRecords(state.afterAuxiliary2,forceWord))return false;
    if(!stepRecords(state.final11,forceWord))return false;
    if(!init::updateFilterPair(state.f2,forceWord,dispatch,math))return false;
    // The actual F1 edge is a tailB. In this semantic C++ composition return
    // its OWN completion directly; no Source LR/frame/return ABI is emulated.
    return init::updateFilterPair(state.f1,forceWord,dispatch,math);
}

bool preworkForce1(const PreworkState& state,const PreworkProviders& providers,
                  const prep::FilterDispatch& dispatch,
                  const init::FilterUpdateMath& math) noexcept {
    return prework(state,providers,1u,dispatch,math);
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
