#pragma once

namespace reloaded::dsp::compressor::mac {

// Explicit semantic OWN values, no defaults or Source/carrier layout.
struct ToneRatePhysicalValues {float p0,p1,p2,p3;};
struct ToneRateTerms {float t3,t4,t5,t6;};

// Pure computation for the algebra retained at16cd9fc..16cda70. Fs and all
// four physical inputs are supplied by VALUE, positive normal binary32; Fs/p2
// therefore cannot be zero. No public interval/default or native-value claim.
//
// Apple ARM64, FPCR exactly0 or01000000, inherited without any writes/scopes.
// Surrounding contraction/reassociation disabled; F32/F64 conversions and
// explicit FMADD64/MUL64/narrowing boundaries are retained. FPSR may accrue
// flags. Any nonfinite intermediate/result rejects. Normal/zero exact-word
// oracle coverage is separate from broad inherited FZ/subnormal behavior.
//
// output is a live exclusive OWN four-float object, never a Source address.
// Input values may have been read from that object by the caller; computation
// stages all four results before publication. Any false leaves all four
// outputs unchanged, including late overflow. This is OWN support policy,
// not the observed native error-return or publication contract.
//
// Does not read/write t0..t2, mode/control, histories, dirty, rate cache,
// opaque bytes, model/provider, carrier, defaults or any owner preparation.
// No allocation, captured pointer, fallback, automatic reset or integration.
bool computeToneRateTerms(float Fs,ToneRatePhysicalValues physical,
                          ToneRateTerms& output) noexcept;

} // namespace reloaded::dsp::compressor::mac
