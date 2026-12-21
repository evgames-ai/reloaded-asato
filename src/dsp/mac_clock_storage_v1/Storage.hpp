#pragma once
#include "../mac_room_initialization_v1/BasePrepare.hpp"

namespace reloaded::dsp::experimental::mac_clock_storage_v1 {
using Record =
    ::reloaded::dsp::experimental::mac_room_initialization_v1::BaseSmoothingRecord;
using Ranges = std::array<std::span<Record>,3>;

// Own lifetime/storage for the SAME Base.records array used by targets/clocks.
// This binds three already initialized null/empty views; it does not clear or
// adopt foreign storage and never constructs a second smoothing-record state.
// The array must outlive this noncopyable/nonmovable owner. Records/metadata
// must not be mutated concurrently or by allocation hooks. The owner has
// exclusive control of backing storage and the three views until destruction.
//
// The recovered1642980 paths implemented here are initially-null allocation
// and append inside existing capacity. Each exposed32B record is constructed
// with the recovered eight raw words. malloc must return normally, with valid
// disjoint storage; a null result is OWN unsupported, not Source error behavior.
// The cold Source copy edge has zero bytes: its memory effect is empty here.
// This is not call-trace/errno/interposition/purity or native-lifecycle proof.
//
// The actual configuration caller supplies uint8 counts; admitted resulting
// lengths are0..255. In-capacity regrowth reconstructs trimmed records. Growing
// a non-null allocation beyond capacity reaches a distinct unresolved cleanup
// in Source; it is rejected BEFORE any allocation/record/view mutation here.
// No default/noop implementation of that cleanup or private global is supplied.
//
// false latches OWN unsupported. Existing records and views are retained by
// these admission failures; external changes are never rolled back. No retry
// or implicit reset. These booleans are not the void Source helper's returns.
// This is storage construction only, not complete configuration/prepare,
// current native/public/cold/parent binding, outer prescale or renderer proof.
class OwnedClockRanges final {
public:
    explicit OwnedClockRanges(Ranges&) noexcept;
    ~OwnedClockRanges() noexcept;
    OwnedClockRanges(const OwnedClockRanges&)=delete;
    OwnedClockRanges& operator=(const OwnedClockRanges&)=delete;
    OwnedClockRanges(OwnedClockRanges&&)=delete;
    OwnedClockRanges& operator=(OwnedClockRanges&&)=delete;

    bool append(std::size_t range,std::size_t additional) noexcept;
    // The separately observed configuration shrink changes only the end/view;
    // it neither destroys/zeros records nor frees/reduces backing capacity.
    bool shrink(std::size_t range,std::size_t length) noexcept;

    bool supported() const noexcept { return bound_ && !failed_; }
    // Fresh ownership/extent admission for the enclosing direct configuration.
    bool valid() const noexcept { return shape(); }
    std::size_t capacity(std::size_t range) const noexcept {
        return range<3 ? capacity_[range] : 0;
    }
    Ranges& ranges() const noexcept { return ranges_; }

private:
    bool shape() const noexcept;
    bool fail() noexcept { failed_=true; return false; }
    Ranges& ranges_;
    std::array<Record*,3> storage_{};
    std::array<std::size_t,3> capacity_{};
    bool bound_=false;
    bool failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_clock_storage_v1
