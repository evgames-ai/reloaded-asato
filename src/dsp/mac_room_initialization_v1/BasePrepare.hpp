#pragma once
#include "../mac_cab_v1/Arithmetic.hpp"
#include "../mac_room_prepare_v1/PrepareConfig.hpp"
#include <array>
#include <cstddef>
#include <cstdint>
#include <span>

namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
// Numeric stride of the three actual17764b0 record ranges, not a Source class
// or a physical-gain scheduler. The first20B are opaque and remain untouched.
// This is the ONE owning storage for these fields, never a gain-state mirror.
struct BaseSmoothingRecord {
    std::array<std::uint32_t,5> preserved;
    float timeValue;   // +14: input; no milliseconds/unit/default inferred.
    float samples;     // +18: MAXNM(RN(timeValue*freshFs),1), still float.
    float sampleRate;  // +1c: fresh config Fs for this nonempty range.
};
static_assert(sizeof(float)==4);
static_assert(sizeof(BaseSmoothingRecord)==32);
static_assert(offsetof(BaseSmoothingRecord,preserved)==0);
static_assert(offsetof(BaseSmoothingRecord,timeValue)==0x14);
static_assert(offsetof(BaseSmoothingRecord,samples)==0x18);
static_assert(offsetof(BaseSmoothingRecord,sampleRate)==0x1c);

using BasePrepareConfig =
    ::reloaded::dsp::experimental::mac_room_prepare_v1::PrepareConfig;
struct BasePrepareState {
    std::uint8_t& ready;       // I+28 semantic storage.
    std::uint32_t& blockSize;  // I+70, explicit32 after hook1.
    std::uint32_t& mode;       // I+2c, read AFTER hook2.
    const std::uint8_t& flag0; // byte[[I+10]+e4], snapshotted before hook1.
    const std::uint8_t& flag1; // byte[[I+10]+ee], snapshotted before hook1.
    std::array<std::span<BaseSmoothingRecord>,3> records;
};

// Only OWN hooks and contexts. They represent actual calls1642548,1643524,
// 1643a88, not Source function pointers or recovered subobject ABI. Hook1 may
// update config/record ranges before they are loaded; hook2 may update mode;
// each may mutate the supplied semantic fields or its OWN state. They must
// return normally, preserve the live state/config/hooks/reference identities,
// and not mutate protected administrative storage or shared/unowned objects.
// Context lifetime and COMPLETE extent disjointness are caller premises; the
// implementation checks its starting byte only. No async/external writer.
// false means OWN unsupported, NOT the legitimate Source false return.
struct BasePrepareHooks {
    void* context=nullptr;
    bool (*initializeFlags)(void*,std::uint8_t,std::uint8_t,
                            BasePrepareState&,BasePrepareConfig&) noexcept=nullptr;
    bool (*force)(void*,std::uint32_t,
                  BasePrepareState&,BasePrepareConfig&) noexcept=nullptr;
    bool (*updateMode)(void*,std::uint32_t,
                       BasePrepareState&,BasePrepareConfig&) noexcept=nullptr;
};

enum class BasePrepareResult : std::uint8_t {
    unsupported,
    sourceFalse,
    sourceTrue
};

// Selected finite numeric/ordering projection17764b0..1776770. Distinct live,
// initialized, accessible core references are required. On positive entry,
// records must be whole32B/aligned, mutually disjoint, and disjoint from the
// core/view/config/hooks/context. Empty ranges do not load config Fs or time.
// No automatic clamping/rate fallback, physical-gain reseed or unit scaling.
//
// After the minimal ready/config address guard, ready=(ENTRY Fs>0) is stored.
// Finite ENTRY Fs<=0 then returns sourceFalse WITHOUT hooks/range validation;
// unused invalid values remain untouched. Nonfinite ENTRY Fs rejects OWN.
// On positive entry, missing hooks/core/range/numeric failures may happen
// after ready, hooks, block32 or earlier range/group writes. No rollback:
// caller latches unsupported; a later call is not an implicit recovery.
//
// SourceTrue uses saved positive ENTRY Fs, even if hooks change config,
// ready or mode. Hook2 receives1; hook3 receives fresh mode after hook2.
// Hooks may alter prior record stores, so they are not final-state promises.
// ARM64 RN/qualified FP environment, no traps and finite used arithmetic are
// OWN admission conditions. This does not supply native cold/public binding,
// complete host effects, a Source pointer return, or wholeRoom/CAB approval.
BasePrepareResult prepareBase(BasePrepareState&,BasePrepareConfig&,
                              const BasePrepareHooks&) noexcept;
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
