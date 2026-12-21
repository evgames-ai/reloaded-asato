#pragma once
#include <array>

namespace reloaded::dsp::drives::mac {

// OWN typed fields only; no Source descriptor ABI, data factory or ROM choice.
struct ConditionerWeightsView {
    const std::array<float,2112>& dense; // 2*32 + two output-major 32*32 matrices.
    const std::array<float,96>& bias;
};

// Explicit ordinary activation dependency; no host tanhf/PE fallback binding.
// Current CF metadata identifies the retained call target as libSystem tanhf,
// but neither this view nor synthetic identity tests establish host=VM math.
// Provider must return normally, preserve FPCR and every numerical owner,
// allocate/lock nothing, and modify only its independent context. It must
// assign output on true.
// False is an OWN failure signal; a true nonfinite/unassigned output fails.
struct ConditionerActivationProvider {
    bool (*evaluate)(void* context,float input,float& output) noexcept=nullptr;
    void* context=nullptr;
};

// Exact OWN domain: FPCR 0 or 0x01000000 (RN, FZ0/1), inherited, never set here.
// Provider must preserve FPCR even on false. A detected provider violation
// returns false but does not repair its FPCR/owner writes; such providers are
// outside the supported domain. FPSR/errno/observer-order are not qualified.
bool supportsCurrentFpEnvironment() noexcept;

// Complete finite disjoint arithmetic of retained [16dda4c,16de330),
// conditional on the explicit provider. 2->32->32->32; bias first, literal
// ascending input FMADD chain; all 32 preactivations before any activation.
// Provider is invoked 96 times on success. No projection, reset, GRU, controls,
// Native selection, default provider, allocation, locks or file/model loading.
//
// Caller supplies live inputs/tensors and accessible, float-aligned spans of
// exactly 32 output and 64 scratch floats. Write spans must be disjoint and
// disjoint from inputs/tensors/view/provider descriptor. Readonly spans may
// coincide. Provider context is independent under its explicit contract.
// All input/tensor values must be finite. Old scratch/features need not be.
//
// Structural/initial FP/finite rejection precedes any numerical mutation.
// Later nonfinite FMA/provider failure can retain completed scratch writes;
// the failing preactivation/activation is not published to scratch. Features
// remain byte-for-byte unchanged on every false under provider conformance.
// No rollback/fallback. Success publishes all features only after the 96th
// provider return; scratch[0..31]=features, [32..63]=last preactivations.
// -fno-fast-math -ffp-contract=off -frounding-math; explicit OWN FMADD.
bool conditionFeatures(const std::array<float,2>& inputs,
                       const ConditionerWeightsView&,
                       float* features32,float* scratch64,
                       const ConditionerActivationProvider&) noexcept;

inline bool conditionFeatures(const std::array<float,2>& inputs,
                              const ConditionerWeightsView& weights,
                              std::array<float,32>& features,
                              std::array<float,64>& scratch,
                              const ConditionerActivationProvider& activation) noexcept {
    return conditionFeatures(inputs,weights,features.data(),scratch.data(),activation);
}
} // namespace reloaded::dsp::drives::mac
