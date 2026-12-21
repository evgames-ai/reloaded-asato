#pragma once
#include "../mac_clock_storage_v1/Storage.hpp"
#include "../mac_host_defaults_v1/Defaults.hpp"
#include "../mac_room_composition_v1/Finish.hpp"

namespace reloaded::dsp::experimental::mac_host_prepare_v1 {
namespace in=::reloaded::dsp::experimental::mac_room_initialization_v1;
namespace cs=::reloaded::dsp::experimental::mac_clock_storage_v1;
namespace hc=::reloaded::dsp::experimental::mac_host_control_v1;
namespace cp=::reloaded::dsp::experimental::mac_room_composition_v1;

// ONE live semantic representation of H28/H30 and H40/H48. The first view
// addresses actual float objects; the second addresses actual float* objects.
// Neither view owns backing memory or contains a second saved audio block.
struct BufferViews { std::span<float> elements; std::span<float*> channels; };

// Typed OWN storage for the recovered stride4/stride8 buffer helpers. Bind
// initially null/empty views only; do not adopt or clear foreign storage. The
// stable view object outlives this noncopyable/nonmovable owner. Exclusively
// own views/backing/capacities, with no async writer, allocator interposition,
// reentry or allocation hook. Ordinary platform allocation must return valid
// disjoint storage normally. A null result is OWN unsupported, not a Source
// exception model. Pointer size8, IEEE binary32 and zero-null representation
// are selected ARM64 premises; no Source object/layout cast is performed.
//
// reset changes only logical end. Append reconstructs/zeroes the appended
// extent, retaining the prefix. Cold capacity is exactly requested length.
// Nonnull-old relocation reaches opaque Source cleanup: reject BEFORE that
// helper's allocation/mutation; caller's preceding reset/stores survive.
// Cold memmove0 has an empty memory effect here, not a library-call/errno/
// allocator/FP-status/exception equivalence claim. Destruction is OWN teardown
// only. Every false latches unsupported; no rollback/retry/implicit recovery.
class OwnedHostBuffers final {
public:
    explicit OwnedHostBuffers(BufferViews&) noexcept;
    ~OwnedHostBuffers() noexcept;
    OwnedHostBuffers(const OwnedHostBuffers&)=delete;
    OwnedHostBuffers& operator=(const OwnedHostBuffers&)=delete;
    OwnedHostBuffers(OwnedHostBuffers&&)=delete;
    OwnedHostBuffers& operator=(OwnedHostBuffers&&)=delete;
    bool resetElements() noexcept;
    bool resetChannels() noexcept;
    bool appendElements(std::size_t) noexcept; // resulting length0..8160
    bool appendChannels(std::size_t) noexcept; // resulting length0..255
    // Fill a prefix count<=active table length. Only computed pointer positions
    // must be within [elements.begin,elements.end], including one-past-end;
    // this forms pointers only, not32-sample windows. The processing adapter
    // separately requires exactly two complete32-sample saved channels.
    bool populateChannels(std::size_t count,std::uint32_t stride) noexcept;
    bool clearElements() noexcept;
    bool supported() const noexcept { return bound_&&!failed_; }
    bool valid() const noexcept;
    std::size_t elementCapacity() const noexcept { return elementCapacity_; }
    std::size_t channelCapacity() const noexcept { return channelCapacity_; }
    std::span<const float> elementBacking() const noexcept {
        return {elements_,elementCapacity_};
    }
    std::span<float* const> channelBacking() const noexcept {
        return {channels_,channelCapacity_};
    }
    BufferViews& views() const noexcept { return views_; }
private:
    bool fail() noexcept { failed_=true; return false; }
    BufferViews& views_;
    float* elements_=nullptr;
    float** channels_=nullptr;
    std::size_t elementCapacity_=0,channelCapacity_=0;
    bool bound_=false,failed_=false;
};

// Actual SAME semantic fields used by Base, Finish and post-prescale route.
// Base.blockSize IS H8; Base.records IS the three actual clock range views.
// Base.mode, target.controlMode and resourceMode are THREE distinct words.
// slot0 is the SAME uint64 presence word consumed by Processing/Finish; slot1
// is the SAME typed OWN Finish handle slot. No pointer shadow or ABI cast.
struct DirectHostState {
    in::BasePrepareState& base;
    std::uint32_t& inputCount;       // H18
    std::uint32_t& outputCount;      // H1c
    std::uint32_t& copiedCount;      // H20
    std::uint32_t& savedStride;      // H24
    std::uint32_t& resourceMode;     // Hb0
    std::uint64_t& slot0;            // Ha0
    cp::FinishHandleView*& slot1;    // Ha8
    float& smoothingTime;           // Hb4
};

// Conditional OWN normal-return composition of1642548 and17764b0. The actual
// caller's count bytes0..255 are retained as counts. Configure: block32/count
// stores -> clock resize(input,max(output,1),input) -> resource pair -> reset,
// grow/zero elements -> reset/grow pointer table -> fill with captured stride
// -> clear fresh element extent -> clamp time -> Time/N updates. Prepare then
// uses actual Base Fs/N stores, actual default target force1 and fresh mode.
//
// Direct resource mode0 only. A nonzero mode rejects at the builder edge;
// an old nonnull handle rejects AFTER publishing the new null pair. No old
// handle fields/counter are read. The final mode helper supports equal0;
// a changed mode is stored before rejecting its unresolved builder edge.
// Numeric admission is finite at the reached operations, preserving earlier
// stores; scalar Time precedes its Fs/product check, bulk4 loads/computes precede
// its four Time/N pair stores. Source's one clamped time snapshot spans ALL
// three ranges; Fs/preserved20B are never overwritten by configure.
//
// Typed live initialized fields/admin/lifetimes and complete disjoint storage
// are caller premises; checked local core aliases and ownership/view shapes
// reject before configure's first store. Normal platform/qualified ARM64 RN/noFZ/no traps, no callbacks
// outside declared defaults, no concurrent mutation. P99 clock-owner limits
// apply. All unsupported results latch. Base finite Fs<=0 retains its early
// sourceFalse route without eager unused configuration checks.
//
// This supplies neither a native cold/public/current receiver nor whole parent
// preparation/Finish order, unread prescale, renderer or full25 admission.
class DirectPreparation final {
public:
    DirectPreparation(DirectHostState&,cs::OwnedClockRanges&,OwnedHostBuffers&,
                      hc::HostTargetState&) noexcept;
    DirectPreparation(const DirectPreparation&)=delete;
    DirectPreparation& operator=(const DirectPreparation&)=delete;
    DirectPreparation(DirectPreparation&&)=delete;
    DirectPreparation& operator=(DirectPreparation&&)=delete;
    bool configure(std::uint8_t input,std::uint8_t output) noexcept;
    in::BasePrepareResult prepare(in::BasePrepareConfig&) noexcept;
    // Bind these SAME real adapters into prepareWideGraph. Its one Base call
    // then performs configure/Fs/force1/mode in place; do not call prepare()
    // first. This context and all referenced owners must outlive the hooks.
    // A later graph failure still requires the graph caller's own latch.
    in::BasePrepareHooks baseHooks() noexcept {
        return {this,initialize,force,mode};
    }
    bool supported() const noexcept { return !failed_; }
    cp::FinishState finishView() const noexcept {
        return {state_.base.mode,state_.resourceMode,state_.slot0,state_.slot1};
    }
private:
    bool structure() const noexcept;
    bool fail() noexcept { failed_=true; return false; }
    static bool initialize(void*,std::uint8_t,std::uint8_t,
                           in::BasePrepareState&,in::BasePrepareConfig&) noexcept;
    static bool force(void*,std::uint32_t,in::BasePrepareState&,
                      in::BasePrepareConfig&) noexcept;
    static bool mode(void*,std::uint32_t,in::BasePrepareState&,
                     in::BasePrepareConfig&) noexcept;
    DirectHostState& state_;
    cs::OwnedClockRanges& clocks_;
    OwnedHostBuffers& buffers_;
    hc::HostTargetState& targets_;
    bool failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_host_prepare_v1
