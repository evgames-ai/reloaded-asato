#pragma once
#include "../mac_cab_v1/IRUpdate.hpp"

namespace reloaded::dsp::experimental::mac_ir_controls_v1 {
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;

// Same-owner semantic transcriptions of the nine directly installed selected
// CF callbacks. Three banks have identical observed operation graphs. These
// functions act on actual IRState/grid/loader owners, never record mirrors or
// Source object layouts. Live disjoint initialized OWN storage, qualified
// Apple ARM64 RN/noFZ/no traps and normal conforming _fmodf are premises.
// No callbacks, interposition, concurrent mutation/reentry, errno/FP-status or
// native current/public/cold-instance equivalence is established here.
//
// Finite input, exact signed FCVTZS32: <=9 writes requested microphone,
// custom0 and pending1. Only when abs(loader.target)>3727c5ac, target is
// stored +0 BEFORE Fs/ms loads, FMUL/FMUL/FRINTM/_fmodf and final count store.
// Current remains unchanged. Negative finite values retain their actual
// converted signed value; no index clamp is invented. Exactly10 writes only
// custom1/dirty1; >10 does nothing. Those branches do not consume the loader.
// Custom coefficient provenance/loading is outside this setter, not a hidden
// builder invocation. OWN unsupported numeric admission retains earlier
// stores; it is not a Source return/exception contract.
bool microphone(cab::IRState&,float value) noexcept;

// Record1 is DISTANCE (Source104/114, row axis); record2 is POSITION
// (100/110, column axis). Store raw target first, load current fresh, one
// FSUB then binary32 FMUL by word3d800000(1/16), store increment, set uint64
// remaining16, dirty1. This also happens when target==current. The other
// axis/increment, current values, microphone, custom and loader are untouched.
// Finite reached arithmetic is OWN admission, after the target store. No
// normalization, equality fast path, rounding to grid or unit conversion.
bool distance(cab::IRState&,float value) noexcept;
bool position(cab::IRState&,float value) noexcept;

// Register the SAME three callback/context stores on one actual IR owner.
// This owns only registration/latch; it does not own/duplicate the IR and
// does not seed requested/mode/current/dirty/readiness/coefficients/history.
// Callback values remain the actual three ScalarRecord requested owners.
// Source record context=L is represented by this typed binding's reference
// to that ONE IRState, not a Source pointer or ABI cast.
//
// The binding and owner stay at stable disjoint addresses and outlive every
// callback/probe. Exclusive registration ownership, no reentry or async
// writer. Install once; unsupported latches. No teardown/native lifetime
// claim: caller ends dispatch before destroying the binding. supportProbe
// lets both IR and ordinary/force dispatch stop immediately after a failed
// handler, retaining the record's prefix and the setter's partial stores.
class Binding final {
public:
    explicit Binding(cab::IRState& state) noexcept:state_(state) {}
    Binding(const Binding&)=delete;
    Binding& operator=(const Binding&)=delete;
    Binding(Binding&&)=delete;
    Binding& operator=(Binding&&)=delete;
    bool install() noexcept;
    bool supported() const noexcept {return installed_&&!failed_;}
    const cab::IRState& owner() const noexcept {return state_;}
private:
    static void mic(void*,float) noexcept;
    static void dist(void*,float) noexcept;
    static void pos(void*,float) noexcept;
    static bool support(const void*) noexcept;
    cab::IRState& state_;
    bool installed_=false,failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_ir_controls_v1
