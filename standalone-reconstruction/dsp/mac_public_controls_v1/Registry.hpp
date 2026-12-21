#pragma once
#include "SelectedDescriptors.hpp"
#include "../mac_common_controls_v1/Controls.hpp"
#include "../mac_room_initialization_v1/ControlDefaults.hpp"
#include <array>
#include <span>
#include <string_view>

namespace reloaded::dsp::experimental::mac_public_controls_v1 {
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;
namespace common=::reloaded::dsp::experimental::mac_common_controls_v1;
namespace init=::reloaded::dsp::experimental::mac_room_initialization_v1;

// Stable OWN snapshot of the captured descriptor data. These exact local DSP
// IDs are not SDK IDs or a qualified group/normalization/restore mapping.
struct Descriptor {
    std::string_view id,name,unit;
    std::uint32_t controlMode,kind;
    init::ControlDefault defaults;
    float skew;
};

// Owns descriptor snapshots, ONE parameter value per DefaultSlot and typed
// scalar adapter contexts. The only ScalarRecords are the SAME first31 owned
// by the installed Common Binding. No gain/IR/filter/Room state is duplicated.
// Stable accessible initialized disjoint storage, exclusive access, normal
// return and RN32/noFZ/no traps remain caller premises. Stop before teardown;
// the common binding, graph, records and pointer table must outlive Registry.
class Registry final {
public:
    explicit Registry(const common::Binding& binding) noexcept:common_(binding) {}
    Registry(const Registry&)=delete;
    Registry& operator=(const Registry&)=delete;
    Registry(Registry&&)=delete;
    Registry& operator=(Registry&&)=delete;

    // Checks identities/modes and seeds the ONE slot value from the captured
    // R.candidate, as the parameter constructor does. No Q mutation, defaults,
    // callback dispatch, Source object/vtable or prepared state is installed.
    // An unsuccessful or repeated bind latches unsupported without rebinding.
    bool bind() noexcept;
    bool supported() const noexcept {return bound_&&!failed_&&common_.supported();}

    // The existing default traversal projects and stores that SAME slot value
    // before the adapter delivers it to Q. No equality skip or tiny-residue
    // correction. This is OWN composition of the captured default/adapter
    // contracts; Source publication/cleanup/whole-instance chronology is open.
    bool applyDefaults() noexcept;

    // Already-physical captured local-ID -> bound scalar invoke boundary.
    // NO SDK normalization, clamp, P.value write, eager common callback or
    // restore/public setter bookkeeping is inferred. Unknown ID returns false
    // without mutation or a support-latch change; reached adapter failure
    // latches false, retaining its dirty/count/requested prefix.
    bool invokePhysical(std::string_view localId,float value) noexcept;

    std::span<const Descriptor,31> descriptors() const noexcept {return descriptors_;}
    // Read-only access to the ONE stored value. DefaultSlot.apply/context
    // stay private, so callers cannot bypass the registry support latch.
    const float* parameterValue(unsigned index) const noexcept;
    const cab::ScalarRecord* record(unsigned index) const noexcept;
private:
    struct Context {
        cab::ScalarRecord* record=nullptr;
        const common::Binding* binding=nullptr;
        unsigned index=0;
        bool failed=false;
    };
    static bool deliver(void*,float) noexcept;
    const common::Binding& common_;
    std::array<Descriptor,31> descriptors_{};
    std::array<init::DefaultSlot,31> slots_{};
    std::array<Context,31> contexts_{};
    bool bound_=false,failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_public_controls_v1
