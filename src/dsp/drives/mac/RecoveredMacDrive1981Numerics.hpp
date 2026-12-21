#pragma once
#include <array>
namespace reloaded::dsp::drives::mac1981 {
// OWN views, not Source objects. No coefficient/data selection or conversion.
struct ConditionerWeightsView {
    const std::array<float,544>& dense;
    const std::array<float,48>& bias;
};
struct ProjectionWeightsView {
    const std::array<float,2304>& scaleMatrix;
    const std::array<float,2304>& offsetMatrix;
    const std::array<float,144>& scaleBias;
    const std::array<float,144>& offsetBias;
};
struct ProjectionTargetsView {
    std::array<float,144>& scale;
    std::array<float,144>& bias;
};
// Explicit dependency; no automatic host tanhf/PE table binding. Current CF
// metadata names tanhf, but numerical host=VM behavior is not established.
// Provider returns normally, preserves FPCR/owners and allocates/locks nothing;
// it may read owners, modify only independent context and assign output on
// true. False/nonfinite/unassigned output fails before current activation store.
struct ConditionerActivationProvider {
    bool (*evaluate)(void*,float,float&) noexcept=nullptr;
    void* context=nullptr;
};
// Only FPCR0 /01000000: RN with FZ0/1, inherited and never set here.
// Provider must preserve FPCR even on false. A detected violation returns false
// without repairing its side effects; such providers are outside this domain.
bool supportsCurrentFpEnvironment() noexcept;
// Retained2->16->16->16. All16 dense outputs precede each activation epoch;
// literal input-ascending FMADD. Success calls provider48 times and publishes
// features only at the end. scratch lower=features, upper=last preactivations.
// Raw fixed spans of16/32 live float objects allow defined alias rejection;
// writes mutually disjoint and disjoint from numerical inputs/view/provider.
// Readonly spans may coincide. Inputs/tensors/used arithmetic finite; old
// features/scratch may be arbitrary. Structural/initial rejection is before
// mutation. Late arithmetic/provider failure retains earlier scratch writes,
// skips the failing neuron store, and leaves features unchanged under provider
// conformance. No rollback/fallback or inter-thread publication guarantee.
bool conditionFeatures(const std::array<float,2>&,const ConditionerWeightsView&,
                       float* features16,float* scratch32,
                       const ConditionerActivationProvider&) noexcept;
inline bool conditionFeatures(const std::array<float,2>& in,const ConditionerWeightsView& w,
                              std::array<float,16>& f,std::array<float,32>& s,
                              const ConditionerActivationProvider& p) noexcept {
    return conditionFeatures(in,w,f.data(),s.data(),p);
}
// Retained3x16x48 target-only projection. Initializes both entire144 arrays
// before FMLA, then layer/feature/four-output-group order. Initial target values
// are discarded. All input/view/model spans disjoint from two disjoint targets.
// Structural/initial FP/finite failure does not mutate targets. Later overflow
// leaves both bias copies and completed groups in place; the failing four-lane
// scale+bias pair is not stored. No rollback. No state beyond these two targets
// is addressed: currents/hidden/networkScratch are absent from this API.
bool projectTargets(const std::array<float,16>&,const ProjectionWeightsView&,
                    const ProjectionTargetsView&) noexcept;
// AppleARM64, -fno-fast-math -ffp-contract=off -frounding-math; explicit fusion.
// No allocation/locks, reset, projection in conditioner, GRU, controls, Native,
// factory, default provider or file loading. FPSR/errno/observer order excluded.
} // namespace reloaded::dsp::drives::mac1981
