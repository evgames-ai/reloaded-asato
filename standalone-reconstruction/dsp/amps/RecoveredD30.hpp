#pragma once
#include "RecoveredAmpNetwork.hpp"

namespace reloaded::dsp::amps {

// Exact model layout recovered from 0x140599c30, 0x14059b290 and callers.
// Fields are stored in processing order, rather than original tensor order.
struct D30ModelData {
    NetworkWeights network;
    std::array<float, 4608> scaleMatrix, offsetMatrix;
    std::array<float, 288> scaleBias, offsetBias;
    std::array<float, 576> hyperWeights;
    std::array<float, 48> hyperBias, initialHidden;
};

struct D30State {
    NetworkCondition condition {};
    NetworkState recurrent {};
    std::array<float, 16> features {};
    std::array<float, 32> hyperScratch {};
};

// Private reference-derived model; no runtime PE dependency or allocation.
const D30ModelData& d30ModelData() noexcept;

// Table-based activation from 0x142191940, distinct from networkTanh.
// Qualified for finite inputs, default round-to-nearest FP mode.
float conditionerTanh(float value) noexcept;

// Controls in native network order [volume, cut, master, bass], normalized
// [0,1]. Binding is proved by the native metadata/forwarding callbacks.
void updateD30Condition(const std::array<float, 4>& controls,
                        const D30ModelData& model, D30State& state) noexcept;

// Reproduces loader state followed by the explicit control update. Current
// scale/offset start at zero. Hidden state is copied from the loader's table
// (all 48 entries are zero in this pinned reference).
void prepareD30(const std::array<float, 4>& controls, D30State& state) noexcept;

// Only the real conditioned neural path. Outer fixed gains, output ramp,
// resampling/alignment and model crossfades belong to the surrounding amp.
void processD30NeuralBlock32(const float* input, float* output,
                             D30State& state) noexcept;

} // namespace reloaded::dsp::amps
