#pragma once
#include <array>
#include <cstddef>
#include <cstdint>

namespace reloaded::dsp::timefx::late {
// Complete processing-state projection for the source entry0x14058dfe0.
// Preserves unknown controller/layout bytes. The rings are embedded; rebind
// the two network pointer tables after a copy or restoration.
struct alignas(8) ReverbProcessingState {std::array<std::uint8_t,0x92c50> bytes;};
// Explicit OWN numerical selection; producers/cold/remaining math keep their
// legacy policy. This context owns metadata only, never Source ABI/state.
enum class ReverbProcessingProfile : std::uint8_t { windowsPe, experimentalMacPrimitives };
struct ReverbProcessingContext {
    ReverbProcessingProfile profile=ReverbProcessingProfile::windowsPe;
    bool valid=true;
    bool requiresPrepare=false;
};
bool prepareReverbProcessing(ReverbProcessingProfile,float rate,ReverbProcessingContext&) noexcept;
bool reverbProcessingSupported(const ReverbProcessingContext&) noexcept;
bool validateReverbProcessing(ReverbProcessingContext&) noexcept;
void rejectReverbProcessing(ReverbProcessingContext&) noexcept;
bool requestReverbProcessingProfile(ReverbProcessingProfile,ReverbProcessingContext&) noexcept;
// Checked private profile dispatch; the three-argument overload remains PE.
bool processRecoveredReverbBlock32(float*,float*,ReverbProcessingState&,ReverbProcessingContext&) noexcept;

void bindReverbProcessingStorage(ReverbProcessingState&) noexcept;
// Exact processing composition, including both late algorithms, early
// reflections, tone, latency alignment, source mix and bypass smoothers.
// Construction/parameter scheduling is separate; arbitrary bytes are unsafe.
void processRecoveredReverbBlock32(float* left,float* right,ReverbProcessingState&) noexcept;
// Exposed numeric sub-compositions for private qualification. The pointers
// must reference their complete original-layout state in the enclosing object.
void processReverbAlgorithmABlock32(float*,float*,std::uint8_t*) noexcept;
void processReverbAlgorithmBBlock32(float*,float*,std::uint8_t*) noexcept;
void processReverbLateSelectionBlock32(float*,float*,std::uint8_t*) noexcept;
void resetReverbAlgorithmA(std::uint8_t* algorithmState,ReverbProcessingProfile) noexcept;
// Numeric mode callback0x14058be50. Receives the full controller object's
// base, which precedes ReverbProcessingState by0x1c0 bytes.
void setRecoveredReverbMode(std::uint8_t* fullController,float mode,
                            ReverbProcessingProfile=ReverbProcessingProfile::windowsPe) noexcept;
} // namespace reloaded::dsp::timefx::late
