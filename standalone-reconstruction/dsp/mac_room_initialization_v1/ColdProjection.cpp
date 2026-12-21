#include "ColdProjection.hpp"
#include "../mac_room_prepare_v1/ColdData.hpp"
#include "../mac_cab_v1/Arithmetic.hpp"
#include <cstring>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace room=::reloaded::dsp::experimental::mac_room_v1;
namespace prep=::reloaded::dsp::experimental::mac_room_prepare_v1;
namespace data=::reloaded::dsp::experimental::mac_room_prepare_v1::cold_data;
static_assert(sizeof(float)==4&&sizeof(std::uint32_t)==4);

// Exact current-CF data; independent result reviews pin these source spans.
//1770c04→0c08: VA4f22210 to predelayS18..27 (not a unity-gain guess).
constexpr std::array<std::uint32_t,4> predelayGain0Prefix{
    0x473b8000u,0x42c80000u,0x00000000u,0x00000000u};
//1770e0c→0e10: VA4f1da60 to I16f1e0, dryMaster's first4 words.
constexpr std::array<std::uint32_t,4> dryMasterPrefix{
    0x473b8000u,0x42480000u,0x00000000u,0x00000000u};
//1770dc8→0dcc: VA4f22df0 to I16f1b0. Only words2/3 map to this view.
constexpr std::array<std::uint32_t,4> wetLeftAndPreceding{
    0x00000000u,0x3f800000u,0x473b8000u,0x41200000u};
//177039c→03bc: VA4f22870 to I1c888..897, q2's half of STPq1,q2.
constexpr std::array<std::uint32_t,4> dryRightAndCaches{
    0x00000000u,0x00000000u,0x3f000000u,0x3f800000u};

bool storage(const prep::WidePrepareState& s,const prep::FilterDispatch& dispatch,
             const prep::FilterMath& math) noexcept {
    if(&s.fdn.network!=&s.room.network||!s.filtersInCallOrder[0]||!s.filtersInCallOrder[1]
       ||&s.filtersInCallOrder[0]->network!=&s.room.network.filters[0]
       ||&s.filtersInCallOrder[1]->network!=&s.room.network.filters[1])return false;
    const std::array<const void*,12> addresses{&s,&dispatch,&math,&s.room,&s.fdn,
        &s.fdn.predelay,&s.fdn.early,s.filtersInCallOrder[0],s.filtersInCallOrder[1],
        &s.flagGains,&s.postGains,&s.selectedSend};
    const std::array<std::size_t,12> sizes{sizeof(s),sizeof(dispatch),sizeof(math),sizeof(s.room),sizeof(s.fdn),
        sizeof(s.fdn.predelay),sizeof(s.fdn.early),sizeof(prep::FilterPairPrepareState),
        sizeof(prep::FilterPairPrepareState),sizeof(s.flagGains),sizeof(s.postGains),sizeof(s.selectedSend)};
    std::array<ar::AddressSpan,12> spans;
    for(unsigned i=0;i<spans.size();++i) {
        if(!ar::addressSpan(addresses[i],sizes[i],spans[i]))return false;
        for(unsigned j=0;j<i;++j)if(ar::overlap(spans[i],spans[j]))return false;
    }
    if(math.context) {
        ar::AddressSpan point;if(!ar::addressSpan(math.context,1,point))return false;
        for(const auto& span:spans)if(ar::overlap(point,span))return false;
    }
    return true; // Whole context extents/lifetimes remain caller premises.
}
template<std::size_t N>void clear(std::array<float,N>& values) noexcept {
    std::memset(values.data(),0,N*sizeof(float));
}
template<std::size_t N>void copyWords(std::array<float,N>& values,
                                     const std::array<std::uint32_t,N>& words) noexcept {
    for(unsigned j=0;j<N;++j)values[j]=ar::fromBits(words[j]);
}
void clock(room::PhysicalGain& gain,const data::GainClockWords& words) noexcept {
    gain.timing.sampleRate=ar::fromBits(words.sampleRate);
    gain.timing.smoothingMilliseconds=ar::fromBits(words.smoothingMilliseconds);
    gain.value.current=ar::fromBits(words.current);gain.value.target=ar::fromBits(words.target);
    gain.value.remainingSamples=ar::fromBits(words.remainingSamples);
}
} // namespace

bool projectKnownCold(prep::WidePrepareState& s,const prep::FilterDispatch& dispatch,
                      const prep::FilterMath& math) noexcept {
    if(!storage(s,dispatch,math))return false;
    // Source03b8/03bc: F90 supplies dryLeft's first4 words; FA0 supplies
    // remaining0 and dryRight's Fs/ms/current. q2 supplies its tail/caches.
    clock(s.room.dryLeft,{0x473b8000u,0x41200000u,0u,0u,0u});
    clock(s.room.dryRight,{0x473b8000u,0x41200000u,0u,
                         dryRightAndCaches[0],dryRightAndCaches[1]});
    s.cachedDryPan=ar::fromBits(dryRightAndCaches[2]);
    s.cachedDryScale=ar::fromBits(dryRightAndCaches[3]);

    // Actual ctor03c0(F1),03d0(F2), opposite to the later prepare call order.
    // Reuse the separately qualified numeric constructor projection; do not
    // duplicate its math or install Source callback/control-record pointers.
    if(!prep::initializeFilterNumericProjection(*s.filtersInCallOrder[1],dispatch,math)
       ||!prep::initializeFilterNumericProjection(*s.filtersInCallOrder[0],dispatch,math))return false;

    auto& n=s.room.network;
    clear(n.largeRing); //0980 starts B+30, AFTER all12 FDN heads.
    for(auto& delay:n.modulated) {
        delay.sampleRate=ar::fromBits(data::modulatedFsDelayWords[0]);
        delay.delayMilliseconds=ar::fromBits(data::modulatedFsDelayWords[1]);
        delay.minimumMilliseconds=ar::fromBits(data::modulatedMinimumWord);
        delay.writeIndex=0;clear(delay.ring); //09b0/09d0 head+ring,65540B each.
    }
    s.modulationSourceFs=ar::fromBits(0x473b8000u); //09e4, distinct B+120050.
    for(auto& d:n.damping) {
        d.sampleRate=ar::fromBits(data::dampingPrefixWords[0]); // F-row scale.
        d.previousInput=ar::fromBits(data::dampingPrefixWords[1]);
        d.previousOutput=ar::fromBits(data::dampingPrefixWords[2]);
        d.previousIntermediate=ar::fromBits(data::dampingPrefixWords[3]);
        // Six coefficient words have no qualified initializer here: preserve.
    }
    s.fdn.sampleRate=ar::fromBits(data::controlFsDepthWords[0]);
    n.depth=ar::fromBits(data::controlFsDepthWords[1]);
    s.fdn.decayParameter=ar::fromBits(data::controlScalarSpreadWords[0]);
    n.spread=ar::fromBits(data::controlScalarSpreadWords[1]);
    s.fdn.decayInhibit=data::decayInhibitByte;
    n.dampingBlend=ar::fromBits(data::dampingBlendWord); // One owner for H+14.
    for(unsigned j=0;j<8;++j)clock(n.decay[j],data::fdnGainClocks[j]);
    copyWords(n.inputWeights,data::fdnInputWords);
    copyWords(n.outputLeft,data::fdnLeftWords);copyWords(n.outputRight,data::fdnRightWords);
    copyWords(s.fdn.delayMilliseconds,data::fdnDelayWords);
    for(unsigned j=0;j<8;++j)copyWords(n.matrix[j],data::fdnMatrixWords[j]);
    // gainCache and FDN readHeads/writeHeads are deliberately NOT initialized.

    auto& p=s.fdn.predelay;
    //09dc/e0 sets W8=473b8000, zero-extending X8. No represented X8 writer
    // or BL occurs before STRX8@0bd8: SourceS0=48000 andS4=head0.
    s.predelaySourceFs=ar::fromBits(0x473b8000u);p.head=0;
    p.pending=false;p.active=0; //0bdc/0be0; S10/S14 delaySamples unwritten.
    p.gains[0].timing.sampleRate=ar::fromBits(predelayGain0Prefix[0]);
    p.gains[0].timing.smoothingMilliseconds=ar::fromBits(predelayGain0Prefix[1]);
    p.gains[0].value.current=ar::fromBits(predelayGain0Prefix[2]);
    p.gains[0].value.target=ar::fromBits(predelayGain0Prefix[3]);
    //0be8/0bf0 use R6 pack4f1c0a0={+0,48000} atS28/S2c.
    p.gains[0].value.remainingSamples=0.f;
    p.gains[1].timing.sampleRate=ar::fromBits(0x473b8000u);
    p.gains[1].timing.smoothingMilliseconds=ar::fromBits(0x42c80000u); //0c10.
    p.gains[1].value={0.f,0.f,0.f};clear(p.history); //0bfc S34,65548B.

    //0c20/0c30 clear ONLY early histories, not weights or any early head.
    clear(s.fdn.early.history[0]);clear(s.fdn.early.history[1]);
    for(unsigned j=0;j<4;++j) {
        auto& d=n.diffusers[j];
        d.writeIndex=0;d.readIndex=0;
        d.coefficient=ar::fromBits(j&1u?0xbf1e353fu:0x3f1e353fu);
        clear(d.ring); //0c58/0c80/0ca0/0cc0; only256-float histories.
    }
    //0cc8/0cd4: actual MOVID0.4S,3f<<24 -> I16eca4..b3.
    n.earlyScale=ar::fromBits(0x3f000000u);n.lateScale=ar::fromBits(0x3f000000u);
    n.diffusion=ar::fromBits(0x3f000000u);n.earlyFeedback=ar::fromBits(0x3f000000u);
    copyWords(s.earlyTables.timesLeft,data::earlyTimesLeftWords);
    copyWords(s.earlyTables.timesRight,data::earlyTimesRightWords);
    copyWords(s.earlyTables.weightsLeft,data::earlyWeightsLeftWords);
    copyWords(s.earlyTables.weightsRight,data::earlyWeightsRightWords);

    //0dc0 q21860 +0dd4 q228a0 and0dcc q4f22df0 determine both wet clocks.
    clock(s.room.wetLeft,{wetLeftAndPreceding[2],wetLeftAndPreceding[3],0u,0u,0u});
    clock(s.room.wetRight,{0x473b8000u,0x41200000u,0u,0u,0u});
    //0de0 pack{0,48000},0e10 q4f1da60,0e20ms50 and0df8 Q1=+0.
    clock(s.room.dryMaster,{dryMasterPrefix[0],dryMasterPrefix[1],dryMasterPrefix[2],dryMasterPrefix[3],0u});
    clock(s.room.wetMaster,{0x473b8000u,0x42480000u,0u,0u,0u});
    s.room.requested=0;s.room.current=0;s.room.transitionFlag=0; //0df8/0dec overlap.
    //0e04 clears I16f214..223: an unmodelled word, then lag/branch/head.
    // Main ring bases are I16f224/424. Neither alignment ring is touched.
    s.room.alignment.lag=0;s.room.alignment.branch=0;s.room.alignment.head=0;
    return true;
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
