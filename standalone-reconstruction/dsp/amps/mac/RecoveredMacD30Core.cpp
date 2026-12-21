#include "RecoveredMacD30Core.hpp"

namespace reloaded::dsp::amps::mac {

void processD30CoreBlock32(const float* input, float* output,
                          const D30ModelData& model, D30State& state) noexcept {
    processMacAmpNetworkBlock32(input, output, model.network, state.condition, state.recurrent);
}

bool processD30ConditionedCoreBlock32(const D30NativeControls& controls,
                                     const D30ModelData& model, D30State& state,
                                     const float* input, float* output) noexcept {
    if (!::reloaded::dsp::amps::mac::updateD30Condition(controls, model, state))
        return false;
    processD30CoreBlock32(input, output, model, state);
    return true;
}

} // namespace reloaded::dsp::amps::mac
