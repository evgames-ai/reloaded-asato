#pragma once
#include "../dsp/drives/RecoveredDriveNeuralBackend.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <math.h>

// Named namespace, external inline functions: no unnamed-namespace or
// namespace-static per-TU objects are used as model/provider/seed identities.
namespace reloaded::app::mac_drives {
using Seeds=std::array<dsp::drives::RecurrentState,2>;
// Message-thread first use. An external-inline function's local static is ONE
// entity across TUs, including its address, not one seed pack per TU.
inline const Seeds& drive1981LegacySeeds() noexcept {
    static const Seeds seeds=[] {
        // Direct OWN/legacy reset literals. No PE prepare/conditioner/network,
        // no .5 reset, warmup, profile normalization or Mac cold claim.
#include "../dsp/drives/Drive1981InitialState.inc"
        static_assert(sizeof(initialHiddenWords)==24*sizeof(std::uint32_t),"24 legacy hidden words required");
        Seeds result{}; // both channels: all targets/currents/bias arrays +0
        for(auto& state:result)
            std::memcpy(state.hidden.data(),initialHiddenWords,sizeof(state.hidden));
        return result;
    }();
    return seeds;
}
inline const Seeds& proteinLegacySeeds() noexcept {
    static const Seeds seeds{}; // all five recurrent arrays +0, both channels
    return seeds;
}
inline bool hostTanhf(void*,float input,float& output) noexcept {
    // Explicit current-host libSystem dependency, not host=VM proof.
    output=::tanhf(input);return std::isfinite(output);
}
inline std::array<dsp::drives::Drive1981NeuralBindings,2> drive1981Bindings() noexcept {
    const auto* model=&dsp::drives::recoveredDrive1981Weights();
    const auto& seeds=drive1981LegacySeeds();
    return {{dsp::drives::Drive1981NeuralBindings{model,{hostTanhf,nullptr},&seeds[0]},
             dsp::drives::Drive1981NeuralBindings{model,{hostTanhf,nullptr},&seeds[1]}}};
}
inline std::array<dsp::drives::ProteinNeuralBindings,2> proteinBindings() noexcept {
    const auto* model=&dsp::drives::recoveredProteinWeights();
    const auto& seeds=proteinLegacySeeds();
    return {{dsp::drives::ProteinNeuralBindings{model,{hostTanhf,nullptr},&seeds[0]},
             dsp::drives::ProteinNeuralBindings{model,{hostTanhf,nullptr},&seeds[1]}}};
}
// Supplies stable explicit bindings only. Profile selection belongs solely to
// the ARM64 branch in NativeParameterBinding.h; raw backend defaults stay PE.
} // namespace reloaded::app::mac_drives
