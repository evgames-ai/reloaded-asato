#pragma once
#include "Filter.hpp"

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
struct FilterParameters {
    float sampleRate,frequency,quality,amplitude;
    std::uint32_t mode;
};
// A semantic view of Q+140/Q+17c and Q+1b8 from actual16f2474. Active
// coefficients, postscales, z1/z2 and output clock have ONE owning storage
// in network. The extra two history words per section are explicitly kept
// because the prepare caller clears16B, whereas Main uses only8B.
struct FilterPairPrepareState {
    ::reloaded::dsp::experimental::mac_room_v1::BiquadPairState& network;
    float gainDb; // Q+128, no public/default mapping inferred.
    std::array<FilterParameters,2> parameters;
    std::array<std::array<float,2>,2> extraHistory;
};
// Exact gainFs/epsilon/snap then two section-prepares, including pre-zero5
// coefficients and post-zero4 history words. Mode>9 therefore keeps zero
// coefficients here, though standalone169e220 preserves its incoming values.
// Live initialized disjoint view/network/dispatch/math/provider context is
// required. OWN unsupported may leave earlier stages advanced; caller latches
// failure. No constructor, Source ABI, cold/public binding or atomic rollback.
bool prepareFilterPair(FilterPairPrepareState&,float sampleRate,
                       const FilterDispatch&,const FilterMath&) noexcept;
// Only the numeric projection of separately closed16f30b4: two sections
// {48000,1000,.5,1,mode0,postscale1}, zero coefficient/history before the
// helper, then clock{48000,10,current0,target0,remaining0}. Sets gainDb0.
// Wrapper controls/callback records/cache/flags are outside this view; this
// does not claim a full constructor or that any Room caller invokes it.
bool initializeFilterNumericProjection(FilterPairPrepareState&,
                                       const FilterDispatch&,const FilterMath&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
