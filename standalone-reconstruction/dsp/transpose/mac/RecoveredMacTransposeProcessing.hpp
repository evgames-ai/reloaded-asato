#pragma once
#include "transpose/RecoveredTransposeKernel.hpp"

namespace reloaded::dsp::transpose::mac {
// Explicit ordinary cosine result. No host/PE provider or model is selected.
// A provider must return normally, preserve FPCR and must not inspect or mutate
// audio/kernel storage. It may modify only its disjoint OWN context. Finite
// output is required on
// true; false need not initialize output. No reentry/allocation/locking.
struct CosineProvider {
    bool (*evaluate)(void* context,float angle,float& output) noexcept=nullptr;
    void* context=nullptr;
};

// OWN domain: Apple ARM64, exactly FPCR0 or01000000 (RN, FZ0/FZ1), inherited
// and never changed here. This is not evidence of the Source caller's FPCR.
bool supportsCurrentFpEnvironment() noexcept;

// Retained processing graph [177cf00,177e10c), conditional on the explicit
// cosine provider. Exactly32 writable finite mono samples, disjoint from the
// entire live/exclusive initialized state, provider record and mutable context.
// The provider's unknown context extent is a caller precondition, not inferred
// from its void pointer. No pointer cast to Source storage/ABI is performed.
//
// OWN storage invariant: reader.ring==state.ring.data(), ringSize8192 and both
// indices<8192; caller explicitly rebinds after copying/moving. incomingCount
// is exactly0 or4, signWord<=255, selectedLag1..287, detector period1..2400 and
// fraction[0,1]. Cached speedInteger<=8191/speedFraction[0,1], readFraction[0,1].
// Desired ratio is checked only when consumed and must be finite[0,8191].
// This chosen bound prevents conversion/threshold overflow; it is not a native
// public-control/ratio-setter finding. Active captured period/fraction require
// 1..2400/[0,1] and active inverseLength finite>=0. Inactive captured fields,
// inverseLength (including Inf), unused controls, roots/reserved and overwritten
// scratch are not blanket-scanned. Only selected ring words must be finite.
// Seven used filter cells per stage and blend must be finite. Old incoming0..3
// must be finite only on a count4 entry. Used intermediates must stay finite,
// except the retained inactive 1/floor(0)==Inf forward-arm result.
//
// No reset/prepare/ratio/cold policy, coefficients, data, provider, Native
// integration, outer fades, scheduling, mix helper or automatic recovery.
// Integer scores are updated/searched with literal uint32 modular semantics;
// int32 storage is transferred by bits, without signed-overflow UB.
//
// Initial guard rejection precedes writes. Later false is PARTIAL, not latched
// or transactional: snapshots, completed filter stages, detector writes, ring
// writes and completed audio grain prefix may remain. Filter z1/z2 publish per
// completed stage; readIndex/writeIndex publish after all32 grains, before the
// final blend. A provider failure leaves its current sample unadvanced and
// unpublished, earlier grain prefix unblended. Blend failure may leave an
// earlier blended prefix. Caller must discard/reinitialize through a separate
// explicit owner policy after false; this leaf never retries/falls back.
bool processMacTransposeKernelBlock32(float* samples,TransposeKernelState& state,
                                      const CosineProvider& provider) noexcept;
} // namespace reloaded::dsp::transpose::mac
