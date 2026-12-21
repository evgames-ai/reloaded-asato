#include "Finish.hpp"

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
static_assert(sizeof(std::uint32_t)==4&&sizeof(std::uint64_t)==8);
static_assert(sizeof(FinishHandleView*)==8);
static_assert(std::atomic<std::uint64_t>::is_always_lock_free);

FinishResult finishPrepare(FinishState& state,std::uint64_t returnBits,
                           const FinishProviders& providers) noexcept {
    if(state.flagA!=0) {
        state.flagA=0; //1775838: before loading/calling the I-hook.
        const auto hook=providers.iHook;
        if(!hook)return {FinishStatus::unsupported,returnBits};
        if(!hook(providers.context,state))
            return {FinishStatus::unsupported,returnBits};
    }

    //177584c: do not snapshot B or either slot before the I-hook returns.
    if(state.flagB==0)return {FinishStatus::complete,returnBits};
    state.flagB=0;
    FinishHandleView* const handle=state.slot1;
    state.slot0=0;
    state.slot1=nullptr; //Both 8B stores precede the null test/RMW.
    if(!handle)return {FinishStatus::complete,returnBits};

    //177586c LDADDAL(-1) returns the OLD uint64 value. OLD==0 deliberately
    // wraps the stored value to UINT64_MAX and enters cleanup; OLD==1 does not.
    const std::uint64_t old=handle->counter.fetch_add(
        ~std::uint64_t{0},std::memory_order_acq_rel);
    if(old!=0)return {FinishStatus::complete,returnBits};

    const auto finalizer=providers.finalize;
    if(!finalizer)return {FinishStatus::unsupported,returnBits};
    const std::uint64_t identity=handle->identity;
    if(!finalizer(providers.context,identity))
        return {FinishStatus::unsupported,returnBits};

    //The finalizer's normal return grants no further access to the handle.
    //The unnamed 1ed3848 edge receives the saved identity, not a reloaded one.
    const auto edge=providers.releaseEdge;
    if(!edge)return {FinishStatus::unsupported,returnBits};
    if(!edge(providers.context,identity))
        return {FinishStatus::unsupported,returnBits};
    return {FinishStatus::complete,returnBits};
}
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
