#pragma once
#include "compressor/RecoveredCompFilters.hpp"

namespace reloaded::dsp::compressor::mac {

// OWN numerical leaf for the retained inline Tone fragment16c7f6c..16c8044.
// Seven supplied circuit terms remain OWN-prepared inputs. No physical-value,
// native prepare/cold/carrier/model/provider or commercial-owner ABI claim.
// Rebuilds coefficients only when the full dirty word is nonzero; mode byte0
// selects one branch and every nonzero byte selects the other. Clears dirty
// before32 samples. Keeps the rounded b0*x product, then FMADD and FMSUB.
//
// AppleARM64, FPCR exactly0 or01000000, inherited and never changed here.
// no-fast-math/contract-off/rounding-math; FPSR may accrue flags. Exact-word
// mathematical anchors cover finite normal/zero operations, not all FZ cases.
// Live exclusive state and aligned32-float buffers; input/output must coincide
// exactly or be disjoint, and both must be disjoint from the whole state.
// All used inputs/intermediates must be finite; required divisors nonzero.
// Unused fields are not validated: clean ignores terms/control/mode; dirty mode0
// ignores t3..6; dirty nonzero mode ignores t2 and stale coefficients.
//
// Structural/initial-domain failure writes nothing. Failed coefficient math
// writes nothing. A later audio failure retains committed coefficients/cleared
// dirty and earlier successful frames/histories; failing/rest frames untouched.
// false/guards are OWN support policy, not native error semantics or rollback.
// No allocation, locks, reset, warmup, clamp, gain, parameter tick or fallback.
bool processToneBlock32(const float* input,float* output,Tone32State&) noexcept;

} // namespace reloaded::dsp::compressor::mac
