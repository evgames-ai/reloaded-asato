#pragma once
#include "compressor/RecoveredCompModel.hpp"
#include <array>

namespace reloaded::dsp::compressor::mac {

// WRITTEN_ONLY proposal. These are OWN typed views, not a Source carrier ABI.
// The array shapes are shared with the existing OWN compressor. No function
// obtains compModelData(), selects PE data, resets hidden, prepares a pedal,
// dispatches controls, or implements gains/filters/lifecycle.
struct ConditionerWeightsView {
    const std::array<float,528>& weights; // 16 + two neuron-major16x16 matrices.
    const std::array<float,48>& biases;
};
struct ProjectionWeightsView {
    const std::array<float,1536>& scaleMatrix;
    const std::array<float,1536>& offsetMatrix;
    const std::array<float,96>& scaleBias;
    const std::array<float,96>& offsetBias;
};

// The retained conditioner makes48 scalar calls to1ed44f0, identified by the
// current-CF metadata receipt as _tanhf / libSystem ordinal21. This provider
// represents that ordinary call's numerical result. No default binding to
// host tanhf/PE approximation is supplied: runtime equality is conditional.
// It must return normally with finite output, preserve FPCR and all numerical
// owners/tensors, and may modify only its independent OWN context. A synthetic
// identity provider tests arithmetic, not the manufacturer's activation.
struct ConditionerActivationProvider {
    bool (*evaluate)(void* context,float input,float& output) noexcept=nullptr;
    void* context=nullptr;
};

// OWN finite numerical domain: AppleARM64, exact FPCR0 or01000000 (RN, FZ
// disabled/enabled), no fast-math, contraction off except explicit FMADD/FMLA.
// Inherits and does not change FPCR. These are two proposed OWN domains, not
// evidence of the original caller's FPCR, FPSR, errno or activation binding.
bool supportsCurrentFpEnvironment() noexcept;

// Complete retained numerical graph16c8680..16c8ea4, conditional on provider.
// All tensors and mutable features/scratch must be live, initialized and
// mutually disjoint; readonly tensors may share storage. Finite compression,
// tensors, provider results and used arithmetic are required. The32 scratch
// entries need not have finite old values: both halves are overwritten.
// Writes scratch during the three layers; copies16 features only at the end.
bool conditionFeatures(float compression,const ConditionerWeightsView&,
                       std::array<float,16>& features,std::array<float,32>& scratch,
                       const ConditionerActivationProvider&) noexcept;

// Complete retained numerical graph16c8ea8..16c9298 for disjoint OWN buffers.
// Copies the two96 biases to targets, then feature-major FMA in each48 group.
// Never reads/writes condition.currentScale/currentOffset. The current-CF
// metadata identifies _memcpy at1ed3fa4; its live binding and captured model
// pointer/data identity are not established by these typed copies.
bool projectConditionTargets(const std::array<float,16>& features,
                             const ProjectionWeightsView&,NetworkCondition&) noexcept;

// Complete autonomous inner graph[16c6920,16c7a30), with constants at68c4..691c.
// Exactly32 mono samples, input==output or disjoint128-byte spans. Weights,
// condition and recurrent must be disjoint and disjoint from audio. Finite
// model, input, targets/currents, hidden and used arithmetic are required.
// Old scratch64 is overwritten; targets/tensors/input-outside-inplace remain
// readonly. Currents96 pairs update once per frame, then two8-state layers.
// Native weight/state initialization and first-call chronology are absent.
bool processNetworkBlock32(const float* input,float* output,const NetworkWeights&,
                           NetworkCondition&,NetworkState&) noexcept;

// All three leaves allocate/lock nothing. Guards/false are OWN support only;
// structural/initial-domain rejection precedes mutation. Provider or later
// arithmetic failure may retain earlier writes. There is no fallback/rollback.
} // namespace reloaded::dsp::compressor::mac
