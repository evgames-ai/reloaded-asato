#pragma once
#include "mac/RecoveredMacTransposeProcessing.hpp"
#include <cstdint>

namespace reloaded::dsp::transpose {
enum class TransposeProcessingProfile:std::uint8_t {windowsPe,experimentalMacKernel};
// Separate OWN epoch metadata; never added to/reinterpreted as PE state.
// Provider identity is evaluate+context, not the address of its POD record.
struct TransposeProcessingContext {
    TransposeProcessingProfile profile=TransposeProcessingProfile::windowsPe;
    TransposeProcessingProfile preparedProfile=TransposeProcessingProfile::windowsPe;
    mac::CosineProvider provider{},preparedProvider{};
    bool prepared=false,supported=false;
};
bool sameTransposeCosineProvider(const mac::CosineProvider&,const mac::CosineProvider&) noexcept;
bool transposeProcessingSupported(const TransposeProcessingContext&) noexcept;
void invalidateTransposeProcessing(TransposeProcessingContext&) noexcept;
// Mac support is AppleARM64 + inherited exact FPCR0/FZ1. No new FP scope.
// Snapshot/provider/profile mutation and leaf failure latch unsupported until
// explicit owner prepare. No implicit provider, model, reset or fallback here.
} // namespace reloaded::dsp::transpose
