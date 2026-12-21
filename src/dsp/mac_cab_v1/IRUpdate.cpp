#include "IRUpdate.hpp"
#include <algorithm>

namespace reloaded::dsp::experimental::mac_cab_v1 {
namespace {
bool dispatch(ScalarRecord& r,bool force) noexcept {
    if(!r.callback||(!force&&!r.dirty))return true;
    float value;
    if(force||r.mode!=0||r.remaining==0) {
        value=r.requested; r.current=value; r.dirty=false; r.remaining=0;
    } else {
        value=add(r.current,r.increment); r.current=value; --r.remaining;
    }
    // Read callback/context afresh after the record stores, matching the
    // normal nonalias OWN record domain. Earlier callbacks may mutate r.
    const auto callback=r.callback;
    void* const context=r.context;
    const auto support=r.supportProbe;
    callback(context,value);
    return !support||support(context);
}
bool validCell(const float* data,const IRState& state) noexcept {
    AddressSpan cell,owner;
    if((reinterpret_cast<std::uintptr_t>(data)&3u)
       ||!addressSpan(data,impulseLength*sizeof(float),cell)
       ||!addressSpan(&state,sizeof(state),owner)||overlap(cell,owner))return false;
    for(unsigned i=0;i<impulseLength;++i)if(!finite(data[i]))return false;
    return true;
}
bool validGrid(const GridMorph& g) noexcept {
    return normalized(g.position)&&normalized(g.distance)
        &&normalized(g.targetPosition)&&normalized(g.targetDistance)
        &&finite(g.positionIncrement)&&finite(g.distanceIncrement);
}
}
UpdateResult updateIR(IRState& state,AssetView assets,unsigned bank,bool force) noexcept {
    if(bank>=bankCount)return UpdateResult::unsupported;
    for(auto& record:state.controls)
        if(!dispatch(record,force))return UpdateResult::unsupported;

    if(state.micSwitchPending&&state.loaderGain.value.current==0.f) {
        if(state.requestedMicrophone<0||state.requestedMicrophone>=int(microphoneCount))
            return UpdateResult::unsupported;
        state.currentMicrophone=state.requestedMicrophone;
        state.dirty=true; state.micSwitchPending=false;
        if(scheduleTarget(state.loaderGain,1.f)==TargetResult::unsupported)
            return UpdateResult::unsupported;
        state.fir.history.fill(0.f); state.fir.cursor=0; state.historyCleared=true;
    }
    if(!state.dirty)return UpdateResult::idle;

    if(state.custom) {
        // Nonoverlapping OWN arrays: bit-copy reversal, including signed zeros
        // and payload bits. Upstream custom IR preparation is a separate gate.
        for(unsigned i=0;i<impulseLength;++i)
            std::memcpy(&state.fir.coefficients[i],&state.customForward[impulseLength-1-i],4);
        state.coefficientsReady=true;
        state.grid.positionIncrement=state.grid.distanceIncrement=0.f;
        state.grid.remaining=0;
        state.grid.position=state.grid.targetPosition;
        state.grid.distance=state.grid.targetDistance;
        state.dirty=false; return UpdateResult::updated;
    }

    if(!validGrid(state.grid)||state.currentMicrophone<0
       ||state.currentMicrophone>=int(microphoneCount))return UpdateResult::unsupported;
    auto& g=state.grid;
    const float rowGrid=mul(g.distance,2.f);
    const float rowFloor=maxZero(std::floor(rowGrid));
    const int row=int(rowFloor),nextRow=row+1;
    const float columnGrid=mul(g.position,5.f);
    const float columnFloor=maxZero(std::floor(columnGrid));
    const int column=int(columnFloor);
    const float fx=maxZero(sub(columnGrid,std::trunc(columnFloor)));
    const float ax=sub(1.f,fx);
    const int a=6*row+column,b=6*nextRow+column;
    const std::array<int,4> indices{a,a+1,b,b+1};
    std::array<float,4> weights{};
    unsigned count=2;
    if(nextRow<3) {
        // Actual FNMSUB sign: fused product-minus-floor, not its negation.
        const float fy=maxZero(std::fma(g.distance,2.f,-std::trunc(rowFloor)));
        const float ay=sub(1.f,fy);
        weights={mul(ax,ay),mul(fx,ay),mul(ax,fy),mul(fx,fy)}; count=4;
    } else {weights[0]=ax; weights[1]=fx;}

    for(unsigned corner=0;corner<count;++corner) {
        const auto grid=unsigned(std::min(indices[corner],17));
        if(const auto* cell=assets.cell(bank,unsigned(state.currentMicrophone),grid))
            state.corners[corner]={cell,weights[corner]};
    }
    for(unsigned corner=0;corner<count;++corner)
        if(!finite(state.corners[corner].weight)
           ||!validCell(state.corners[corner].samples,state))return UpdateResult::unsupported;

    state.work.fill(0.f);
    for(unsigned corner=0;corner<count;++corner) {
        const auto& c=state.corners[corner];
        for(unsigned i=0;i<impulseLength;++i) {
            const float product=mul(c.samples[i],c.weight);
            state.work[impulseLength-1-i]=add(state.work[impulseLength-1-i],product);
        }
    }
    // OWN finite-output admission, before morph advance/coefficient delivery.
    // Earlier callbacks/cache/work mutations are deliberately not rolled back.
    for(float value:state.work)if(!finite(value))return UpdateResult::unsupported;
    const bool pending=g.remaining!=0;
    if(pending) {
        g.position=maxZero(add(g.position,g.positionIncrement));
        g.distance=maxZero(add(g.distance,g.distanceIncrement)); --g.remaining;
    } else {
        g.position=g.targetPosition; g.distance=g.targetDistance;
        g.positionIncrement=g.distanceIncrement=0.f;
    }
    std::memcpy(state.fir.coefficients.data(),state.work.data(),sizeof(state.work));
    state.coefficientsReady=true; state.dirty=pending;
    return UpdateResult::updated;
}
} // namespace reloaded::dsp::experimental::mac_cab_v1
