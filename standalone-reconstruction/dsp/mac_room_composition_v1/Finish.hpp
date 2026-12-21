#pragma once
#include <atomic>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_room_composition_v1 {
// Views of caller-owned semantic storage. There is no Source object layout,
// pointer, virtual table, allocation class or implicit counter initialization.
// identity is an OWN token, not an address obtained by casting a Source value.
struct FinishHandleView {
    std::atomic<std::uint64_t>& counter;
    const std::uint64_t& identity;
};
struct FinishState {
    // flagA may refer to the SAME uint32 owner as BasePrepareState::mode.
    std::uint32_t& flagA;
    std::uint32_t& flagB;
    // Two separate 8B slots; neither owns or duplicates the handle/counter.
    std::uint64_t& slot0;
    FinishHandleView*& slot1;
};
struct FinishProviders {
    void* context=nullptr;
    bool (*iHook)(void*,FinishState&) noexcept=nullptr;
    bool (*finalize)(void*,std::uint64_t identity) noexcept=nullptr;
    bool (*releaseEdge)(void*,std::uint64_t identity) noexcept=nullptr;
};
enum class FinishStatus : std::uint8_t {complete,unsupported};
struct FinishResult {
    FinishStatus status;
    std::uint64_t returnBits;
};

// Conditional normal-return projection of saved 1775830..1775888:
// clear A before I-hook; freshly read B afterward; if B!=0 clear B, snapshot
// slot1, clear both slots, then test the snapshot for null. A nonnull handle
// performs ONE uint64 acquire-release add(-1). Cleanup is only for OLD==0.
// The two cleanup providers receive the same saved OWN identity. No handle,
// counter or identity field is read after finalize returns.
//
// Reference identities and administrative storage must remain stable. Only
// storage actually accessed on a taken route must be live and initialized;
// distinct fields/owners must be disjoint, except the intentional Base mode
// alias. Ordinary flags/slots have no concurrent writer. The atomic counter
// supports its declared uint64 RMW semantics; no conventional count meaning
// or initial value is assumed. Providers return normally and may mutate their
// owned context and the supplied semantic fields, without invalidating needed
// views/admin/providers. A finalizer may end the handle/counter/identity's
// lifetime: all necessary identity data was copied before that call.
//
// Providers and handle fields are consulted only when used. No broad upfront
// validation reads/rejects skipped state. Missing/false used providers return
// OWN unsupported with every earlier store/RMW/callback effect retained. That
// status is not a Source return or exception contract. returnBits is copied
// by value, never exposed to a provider, and returned unchanged on every path;
// it is independent of BasePrepareResult's enum representation.
FinishResult finishPrepare(FinishState&,std::uint64_t returnBits,
                           const FinishProviders&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_composition_v1
