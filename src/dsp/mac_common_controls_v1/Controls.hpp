#pragma once
#include "../mac_room_composition_v1/WideGraph.hpp"
#include "../mac_cab_v1/Channel.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_common_controls_v1 {
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;
namespace comp=::reloaded::dsp::experimental::mac_room_composition_v1;

// Source callback context K=I+1f8, represented by REFERENCES to one existing
// OWN graph, never a Source ABI cast. No records/gains/IR/helper/Room state
// are copied. The three extra metadata owners are Source K7c0/7c4/7c8.
// live/cache/counter MUST be the SAME owners read by MainState (K7cc,
// K16f4b4/16f4b8), not Channel.current or any microphone/buffer selector.
struct CommonControlState {
    const comp::WideGraphState& graph;
    std::uint8_t& selectionToggle;
    std::array<std::uint32_t,2>& selectionChoices;
    std::uint32_t& liveSendSelector;
    std::uint32_t& cachedSendSelector;
    std::uint32_t& periodicCounter;
};

//31 directly installed selected-CF roots1778604..177a1e4. Index is the
// actual producer index, not an inferred public parameter enumeration.
//0 chooses the stored selector using FRINTA(value)>0;1/2 clamp [0,2] then
// FCVTAU into the corresponding stored choice. All three write live, request
// actual Channel0 THEN Channel1, reload live/cache, and only when different
// set selectedSend ms10, conditionally target0, and finally clear counter.
// That count uses ONE Fs*bits3c23d70b, not (Fs*.001)*10 or bits3c23d70a.
// The actual177c878 request first promotes any valid unequal PREVIOUS
// request when pending, clears that pending flag, then compares the fresh
// previous request with new input. A changed input stores requested and
// fades the OTHER two banks in Source order before flag1. No settled test,
// new-bank unity assignment or unconditional current snap is invented.
//3/13 store flag0/1, schedule its actual flag gain, then ALWAYS route the
// three actual post gains using the closed177767c helper. No current snap.
//
//4..6 deliver to bank0/1/2 control0 of Channel0;7..12 to control1..6 of
// all three Channel0 banks in order.14..16/17..22 repeat for Channel1.
//23..30 deliver to common.afterModules8[0..7]. These are the SAME existing
// ScalarRecords. Delivery ORs dirty with requested!=value; N is independent
// transitionSamples, not remaining. Only dirty&&N&&mode0 copies N to count;
// requested and (value-freshCurrent)/(N?UCVTF32(N):1) always update.
// No immediate bank/IR/after8 callback call is substituted for delivery.
//
// Invalid index returns false without graph/numeric access. Reached finite
// operands/results are OWN admission; unused fields are not scanned. Changed
// targets precede fresh timing loads/math; false retains all earlier stores
// and stops before later owners. No rollback/retry. Negative finite timing
// follows the actual graph. Normal typed booleans, initialized accessible
// disjoint owners, stable views/tables, RN/noFZ/no traps and conforming normal
// system math/storage preservation are premises. No Source runtime binding,
// errno/FP-status, cold/public/SDK/full25 equivalence is established.
bool apply(const CommonControlState&,unsigned index,float value) noexcept;

// Owns ONLY a reference view,31 registrations and sticky support latch.
// No native/default initializer or callback lifetime/teardown is supplied.
// Stop dispatch before destruction. Binding and captured context remain live
// through supportProbe; later record rebinding cannot redirect that probe.
// Install performs address/identity checks, not numeric or VM validation.
class Binding final {
public:
    explicit Binding(CommonControlState state) noexcept:state_(state) {}
    Binding(const Binding&)=delete;
    Binding& operator=(const Binding&)=delete;
    Binding(Binding&&)=delete;
    Binding& operator=(Binding&&)=delete;
    bool install() noexcept;
    bool supported() const noexcept {return installed_&&!failed_;}
    const CommonControlState& view() const noexcept {return state_;}
    // Checks the SAME record and actual installed callback/context/probe.
    // A public scalar adapter must retain this binding, not replace it.
    bool owns(unsigned index,const cab::ScalarRecord&) const noexcept;
private:
    template<unsigned Index>static void call(void*,float) noexcept;
    static bool support(const void*) noexcept;
    static auto callbackFor(unsigned) noexcept -> void(*)(void*,float) noexcept;
    CommonControlState state_;
    bool installed_=false,failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_common_controls_v1
