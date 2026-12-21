#pragma once
#include "../mac_room_prepare_v1/FilterPair.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace filter_prepare=::reloaded::dsp::experimental::mac_room_prepare_v1;
// Independently observed exact10B at currentCF4f23bcc, result27e4cbaa... .
// Its equality to the neighboring table is observed, never inherited.
inline constexpr filter_prepare::FilterDispatch selectedUpdateDispatch{{
    0x00,0x0d,0x21,0x31,0x49,0x65,0x79,0x9f,0xba,0xb5}};

// Semantic fields consumed by16e9a14, not a Source0x40-byte control ABI.
// callbackPresent admits only the constructor-bound callback for this index,
// with this same semantic owner as context, or the observed null-callback path.
// There is no Source function/object pointer or implicit constructor seed.
struct FilterUpdateControl {
    bool callbackPresent;
    std::uint32_t mode; // Nonzero snaps; distinct from the filter's cached mode.
    std::uint8_t dirty;
    std::uint32_t remaining;
    float increment,current;
    // Source control+30 duration, separate from the live+34 countdown.
    // Reached setters consume this word; updateFilterPair decrements only
    // remaining. Appended OWN semantic field, never a Source ABI overlay.
    std::uint32_t transitionSamples=0;
};
struct FilterCoreCache {
    float frequency,quality,amplitude; // ActualQ1d0/Q1d4/Q1d8 callback outputs.
    std::uint32_t mode;              // ActualQ1dc FCVTAS signed-result bits.
    std::uint8_t dirty;              // ActualQ1e0; only callbacks0..3 set it.
};
struct FilterUpdateState {
    filter_prepare::FilterPairPrepareState& pair;
    std::array<FilterUpdateControl,5> controls;
    std::array<float,4> targets0123;
    // Control4 targetQ128 IS pair.gainDb. It has no second target storage.
    // Callback cache fields remain distinct from both section parameter sets
    // until the common dirty path invokes the section helper in order0,1.
    FilterCoreCache core;
};
struct FilterUpdateMath {
    filter_prepare::FilterMath coefficients;
    void* context;
    bool (*exponential10)(void*,float exponent,float& value) noexcept;
    bool (*remainder32)(void*,float whole,float& value) noexcept;
};

//16e9a14 + five actual16f3fd0..40f8 callback roots +169e8bc.
// Bit0 of force selects force, not its truth value. Null callbacks preserve
// their entire control state. An ordinary last step keeps dirty set until a
// later invocation snaps. The common core flag is checked after callbacks
// and cleared only after both section updates complete. No history reset.
//
// Initialized accessible disjoint state/pair/network/dispatch/math, finite
// admitted operands/intermediates, ARM64 RN environment and normal-returning
// conforming OWN providers are required. Provider contexts may mutate only
// their disjoint owned storage and scalar outputs, and must preserve the FP
// environment. The source-import identity is not a runtime-purity proof.
// Unsupported is an explicit OWN false return with earlier stores retained;
// notably outputGain.target is stored before its duration/remainder work.
// updateDispatch must be the separately observed current169e8bc table, not
// inherited from the neighboring169e220 table. No scheduling of new control
// targets, native cold/default/public binding, native ABI or rollback claim.
bool updateFilterPair(FilterUpdateState&,std::uint32_t force,
                      const filter_prepare::FilterDispatch& updateDispatch,
                      const FilterUpdateMath&) noexcept;

// OWN libSystem composition of the already qualified static import names,
// not execution or observation of any Source callback or runtime binding.
bool systemUpdateExponential10(void*,float exponent,float& value) noexcept;
bool systemUpdateRemainder32(void*,float whole,float& value) noexcept;
inline FilterUpdateMath systemFilterUpdateMath() noexcept {
    return {filter_prepare::systemFilterMath(),nullptr,
            systemUpdateExponential10,systemUpdateRemainder32};
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
