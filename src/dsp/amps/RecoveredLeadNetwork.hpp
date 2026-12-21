#pragma once
#include "RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::amps {
// Real lead/Vishnu leaves 0x1405a3890 and 0x1405a3d60. Shared storage types
// simplify integration with the already qualified 3x16 network. Only the
// first96/192 conditioning entries, first16/32 hidden entries and used upper
// matrix are accessed; all unused fields remain untouched. Both use all128
// scratch entries and a projection of the final16 hidden values.
void processLeadSingleLayerBlock32(const float* input, float* output,
    const NetworkWeights&, NetworkCondition&, NetworkState&) noexcept;
void processLeadTwoLayerBlock32(const float* input, float* output,
    const NetworkWeights&, NetworkCondition&, NetworkState&) noexcept;
}
