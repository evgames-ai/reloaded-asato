#pragma once
#include "../RecoveredReverbProcessing.hpp"
namespace reloaded::dsp::timefx::late::mac {
// Partial processing only:26 supplied Biquad recurrences and14 shared Stereo
// gain sites reuse qualified leaves. Remaining OWN math/producers/cold stay
// legacy. Valid48k,FPCR0/FZ1,finite admitted fields,exclusive liveobjects.
// False latches context and preserves completed prefixes; no PE fallback,
// allocation,FPCRwrites,nativeABI/Sourcecalls or whole-Reverb parity claim.
bool processReverbBlock32(float* left32,float* right32,ReverbProcessingState&,
                          ReverbProcessingContext&) noexcept;
} // namespace reloaded::dsp::timefx::late::mac
