#pragma once
#include "../drives/RecoveredDriveRecurrent.hpp"
#include <array>

namespace reloaded::dsp::amps {

// The second Vishnu branch has two distinct trained GRU3x8 models. It is not
// the GRU2x16/GRU1x16 branch declared in RecoveredLeadStages.hpp.
template<unsigned Inputs> struct LeadAlternateModelData {
    drives::RecurrentWeights network;
    std::array<float,3*48*32> scaleMatrix,offsetMatrix;
    std::array<float,3*48> scaleBias,offsetBias;
    std::array<float,Inputs*32+2048> hyperWeights;
    std::array<float,96> hyperBias;
    std::array<float,24> initialHidden;
    std::array<float,128> embeddings; // Used only by the front stage.
};
using LeadAlternateFrontModelData=LeadAlternateModelData<21>;
using LeadAlternateBackModelData=LeadAlternateModelData<4>;
struct LeadAlternateState {
    drives::RecurrentState recurrent {};
    std::array<float,32> features {};
    std::array<float,64> hyperScratch {};
};
const LeadAlternateFrontModelData& leadAlternateFrontModelData() noexcept;
const LeadAlternateBackModelData& leadAlternateBackModelData() noexcept;
void updateLeadAlternateFrontCondition(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadAlternateState& state) noexcept;
void updateLeadAlternateBackCondition(const std::array<float,4>& controls,
    LeadAlternateState& state) noexcept;
void prepareLeadAlternateFront(const std::array<float,5>& continuous,
    const std::array<bool,3>& categories,LeadAlternateState& state) noexcept;
void prepareLeadAlternateBack(const std::array<float,4>& controls,LeadAlternateState& state) noexcept;
void processLeadAlternateFrontBlock32(float* samples,LeadAlternateState& state) noexcept;
void processLeadAlternateBackBlock32(float* samples,LeadAlternateState& state) noexcept;
}
