#pragma once
#include "../mac_room_composition_v1/WideGraph.hpp"
#include <span>

namespace reloaded::dsp::experimental::mac_remaining_controls_v1 {
namespace comp=::reloaded::dsp::experimental::mac_room_composition_v1;
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;
namespace prep=::reloaded::dsp::experimental::mac_room_prepare_v1;
namespace init=::reloaded::dsp::experimental::mac_room_initialization_v1;

// Additional fields observed relative to R=I+1c598. All audio/filter/gain/
// scalar owners already exist in graph; none are mirrored here. There is no
// automatic initial value or public parameter name implied by this struct.
struct RoutingMetadata {
    std::array<std::uint8_t,2> enabled; // R200,201.
    std::uint8_t previousAnyEnabled;   // R202, reset edge byte.
    std::array<float,2> levelDb;        // R204,208.
};
// Exact caller-supplied native data subset, not guessed choice values/extent.
// Actual177aaa0 FCVTAS has no clamp. An index outside this explicit span is
// OWN unsupported BEFORE loading table data or changing a child. Data must
// be immutable, finite when reached, and outlive the view/binding.
struct DecayChoices {
    std::int32_t firstIndex;
    std::span<const float> values;
};
struct ControlState {
    const comp::WideGraphState& graph;
    RoutingMetadata& metadata;
    const DecayChoices& decayChoices;
};
enum class Group : std::uint8_t {afterModules,afterAuxiliary,final,auxiliary};

// Actual entries8+2+11+2, with the SAME R/D/F/A owners as their constructors.
// Calls to existing FDN helpers use the same network/predelay/early owners.
// Full finite arithmetic and ARM64 RN preconditions are inherited. Simple
// stores preserve raw float bits. Later unsupported arithmetic/helper results
// retain all preceding stores/calls; no rollback, fallback or implicit retry.
// apply requires the coherent initialized storage admitted by Binding::install
// and stable references/tables. It performs no VM/lifetime/native ABI proof.
bool apply(const ControlState&,Group,unsigned index,float value) noexcept;

class Binding {
public:
    explicit Binding(ControlState state) noexcept:state_(state) {}
    Binding(const Binding&)=delete;
    Binding& operator=(const Binding&)=delete;
    bool install() noexcept;
    bool supported() const noexcept {return installed_&&!failed_;}
    const ControlState& view() const noexcept {return state_;}
private:
    ControlState state_;
    bool installed_=false,failed_=false;
    template<unsigned Index>static void call(void*,float) noexcept;
    static bool support(const void*) noexcept;
};
namespace detail {
// Shared numeric-address/semantic-identity admission for binding and the
// separately documented local constructor projection. No scalar is loaded.
bool admit(const ControlState&,const void* binding=nullptr,
           std::size_t bindingBytes=0) noexcept;
}
} // namespace reloaded::dsp::experimental::mac_remaining_controls_v1
