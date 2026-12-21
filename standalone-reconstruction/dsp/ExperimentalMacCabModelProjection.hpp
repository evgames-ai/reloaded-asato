#pragma once
#include "cab/RecoveredStockCab.hpp"
#include "amps/mac/RecoveredMacFloatParameterMapping.hpp"
#include "RecoveredParameterTarget.hpp"
#include "mac_public_controls_v1/SelectedDescriptors.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <type_traits>

namespace reloaded::dsp::experimental {

// OWN investigative model-to-physical policy. This does not recover the
// manufacturer's global seed/import order or public equality/dispatch path.
// It emits values for ExperimentalMacStockCab's narrow stock/Room-off API;
// cabinet, microphones and booleans remain the current binding's values.
// No callbacks, SDK IDs, descriptors, model storage or FPCR are modified.
// Use one owner per independently serialized epoch, outside concurrent access.
class MacCabModelProjection final {
public:
    // On false neither the state nor output changes. Rejecting input/output
    // aliasing is an OWN guard that keeps the saved model unchanged.
    bool project(const cab::StockCabParameters& model,
                 cab::StockCabParameters& physical) noexcept {
        if(&model==&physical)return false;
        State next=state_;
        if(!next.seeded&&!seed(next))return false;
        cab::StockCabParameters result=model;
        for(unsigned side=0;side<2;++side) {
            const auto& input=model.mic[side];
            const std::array<float,4> values{
                input.levelDecibels,input.pan,input.distance,input.position};
            const unsigned first=side==0?7u:17u;
            for(unsigned field=0;field<4;++field) {
                const unsigned slot=first+field;
                const auto descriptor=realDescriptor(slot);
                auto publicDescriptor=descriptor;
                publicDescriptor.interval=0.f;
                float publicNormalized=0.f;
                if(!amps::mac::macFloatToNativeNormalized(
                        publicDescriptor,values[field],publicNormalized))return false;
                if(amps::mac::setMacFloatParameterNormalized(
                        descriptor,publicNormalized,next.targets[slot])
                        ==amps::mac::MacFloatParameterUpdate::rejected)return false;
            }
            auto& output=result.mic[side];
            output.levelDecibels=next.targets[first];
            output.pan=next.targets[first+1];
            output.distance=next.targets[first+2];
            output.position=next.targets[first+3];
        }
        state_=next;
        physical=result;
        return true;
    }

    // The31 values are seeds plus the eight persistent float targets, NOT a
    // complete native registry. Other fields bypass these seeds unchanged.
    const std::array<float,31>& ownTargets() const noexcept {return state_.targets;}
    bool hasSeededEpoch() const noexcept {return state_.seeded;}

private:
    struct State {
        std::array<float,31> targets;
        bool seeded;
    };
    static_assert(std::is_trivial_v<State>&&std::is_standard_layout_v<State>);
    State state_{};

    static float fromBits(std::uint32_t word) noexcept {
        float value;std::memcpy(&value,&word,sizeof(value));return value;
    }
    static amps::mac::MacFloatParameterDescriptor realDescriptor(unsigned slot) noexcept {
        const auto& words=mac_public_controls_v1::selected_data::descriptors[slot]
                              .candidateLowerUpperIntervalSkew;
        return {fromBits(words[1]),fromBits(words[2]),fromBits(words[3]),fromBits(words[4])};
    }
    static bool seed(State& state) noexcept {
        const auto& descriptors=mac_public_controls_v1::selected_data::descriptors;
        static_assert(descriptors.size()==31);
        for(unsigned slot=0;slot<descriptors.size();++slot) {
            const auto& words=descriptors[slot].candidateLowerUpperIntervalSkew;
            const float value=nativeMacParameterTarget(
                fromBits(words[0]),fromBits(words[1]),fromBits(words[2]),fromBits(words[3]));
            if(!std::isfinite(value))return false;
            state.targets[slot]=value;
        }
        state.seeded=true;
        return true;
    }
};
static_assert(std::is_trivially_copyable_v<MacCabModelProjection>);

} // namespace reloaded::dsp::experimental
