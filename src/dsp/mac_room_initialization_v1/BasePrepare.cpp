#include "BasePrepare.hpp"
#include <limits>

#if !defined(__aarch64__)
#error "The selected-CF base prepare projection requires ARM64."
#endif

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
float maximumNumber(float x,float y) noexcept {
    float result;
    asm volatile("fmaxnm %s0, %s1, %s2":"=w"(result):"w"(x),"w"(y));
    return result;
}

struct ProtectedStorage {
    std::array<ar::AddressSpan,8> core{};
    ar::AddressSpan context{};
    bool hasContext=false;
};

bool makeProtected(BasePrepareState& state,BasePrepareConfig& config,
                   const BasePrepareHooks& hooks,ProtectedStorage& out) noexcept {
    const std::array<const void*,8> pointers{{
        &state.ready,&state.blockSize,&state.mode,&state.flag0,&state.flag1,
        &config,&state,&hooks
    }};
    const std::array<std::size_t,8> sizes{{
        sizeof(state.ready),sizeof(state.blockSize),sizeof(state.mode),
        sizeof(state.flag0),sizeof(state.flag1),sizeof(config),sizeof(state),
        sizeof(hooks)
    }};
    for(std::size_t i=0;i<pointers.size();++i) {
        if(!ar::addressSpan(pointers[i],sizes[i],out.core[i]))return false;
        for(std::size_t j=0;j<i;++j)
            if(ar::overlap(out.core[i],out.core[j]))return false;
    }
    if(hooks.context) {
        if(!ar::addressSpan(hooks.context,1,out.context))return false;
        out.hasContext=true;
        for(const auto span:out.core)
            if(ar::overlap(span,out.context))return false;
    }
    return true;
}

bool rangesSupported(const BasePrepareState& state,
                     const ProtectedStorage& protectedStorage) noexcept {
    std::array<ar::AddressSpan,3> ranges{};
    std::array<bool,3> nonempty{};
    for(std::size_t i=0;i<state.records.size();++i) {
        const auto range=state.records[i];
        if(range.empty())continue;
        if(range.size()>std::numeric_limits<std::size_t>::max()
                           /sizeof(BaseSmoothingRecord))return false;
        if(reinterpret_cast<std::uintptr_t>(range.data())
                           %alignof(BaseSmoothingRecord)!=0)return false;
        if(!ar::addressSpan(range.data(),range.size()*sizeof(BaseSmoothingRecord),
                            ranges[i]))return false;
        nonempty[i]=true;
        for(const auto core:protectedStorage.core)
            if(ar::overlap(ranges[i],core))return false;
        if(protectedStorage.hasContext
           &&ar::overlap(ranges[i],protectedStorage.context))return false;
        for(std::size_t j=0;j<i;++j)
            if(nonempty[j]&&ar::overlap(ranges[i],ranges[j]))return false;
    }
    return true;
}

bool updateRange(std::span<BaseSmoothingRecord> records,float sampleRate) noexcept {
    // Called only for a nonempty range: the fresh config load belongs to caller.
    if(!ar::finite(sampleRate))return false;
    std::size_t cursor=0;
    const std::size_t bulk=records.size()&~std::size_t(3);
    for(;cursor<bulk;cursor+=4) {
        // Actual bulk4 stores all four Fs words BEFORE any four time loads.
        for(std::size_t j=0;j<4;++j)records[cursor+j].sampleRate=sampleRate;
        std::array<float,4> times;
        for(std::size_t j=0;j<4;++j)times[j]=records[cursor+j].timeValue;
        for(float value:times)if(!ar::finite(value))return false;
        std::array<float,4> products;
        for(std::size_t j=0;j<4;++j)products[j]=ar::mul(times[j],sampleRate);
        for(float value:products)if(!ar::finite(value))return false;
        std::array<float,4> counts;
        for(std::size_t j=0;j<4;++j)counts[j]=maximumNumber(products[j],1.f);
        for(std::size_t j=0;j<4;++j)records[cursor+j].samples=counts[j];
    }
    for(;cursor<records.size();++cursor) {
        // Actual scalar tail loads time BEFORE its N/Fs pair is stored.
        auto& record=records[cursor];
        const float time=record.timeValue;
        if(!ar::finite(time))return false;
        const float product=ar::mul(time,sampleRate);
        if(!ar::finite(product))return false;
        const float count=maximumNumber(product,1.f);
        record.samples=count;
        record.sampleRate=sampleRate;
    }
    return true;
}
} // namespace

BasePrepareResult prepareBase(BasePrepareState& state,BasePrepareConfig& config,
                              const BasePrepareHooks& hooks) noexcept {
    ar::AddressSpan readySpan,configSpan;
    if(!ar::addressSpan(&state.ready,sizeof(state.ready),readySpan)
       ||!ar::addressSpan(&config,sizeof(config),configSpan)
       ||ar::overlap(readySpan,configSpan))
        return BasePrepareResult::unsupported;
    const float entryFs=config.sampleRate;
    const bool positive=entryFs>0.f;
    state.ready=static_cast<std::uint8_t>(positive);
    if(!ar::finite(entryFs))return BasePrepareResult::unsupported;
    if(!positive)return BasePrepareResult::sourceFalse;

    ProtectedStorage protectedStorage;
    if(!hooks.initializeFlags||!hooks.force||!hooks.updateMode
       ||!makeProtected(state,config,hooks,protectedStorage))
        return BasePrepareResult::unsupported;
    // Both host flags are read before the first opaque boundary.
    const std::uint8_t flag0=state.flag0,flag1=state.flag1;
    if(!hooks.initializeFlags(hooks.context,flag0,flag1,state,config))
        return BasePrepareResult::unsupported;

    state.blockSize=32;
    // Strong OWN disjoint-storage admission after hook1, before record writes.
    // Hook1 may have installed different ranges; pre-hook ranges are not used.
    if(!rangesSupported(state,protectedStorage))
        return BasePrepareResult::unsupported;
    for(std::size_t i=0;i<state.records.size();++i) {
        const auto range=state.records[i]; // fresh range metadata per stage
        if(range.empty())continue;
        const float freshFs=config.sampleRate; // not saved entryFs
        if(!updateRange(range,freshFs))return BasePrepareResult::unsupported;
    }

    if(!hooks.force(hooks.context,1,state,config))
        return BasePrepareResult::unsupported;
    const std::uint32_t freshMode=state.mode;
    if(!hooks.updateMode(hooks.context,freshMode,state,config))
        return BasePrepareResult::unsupported;
    return BasePrepareResult::sourceTrue;
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
