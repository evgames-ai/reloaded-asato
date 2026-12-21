#pragma once
#include "NativeMacDriveComposition.h"
namespace reloaded::app::drive_identity_test {
struct Identity {
    std::array<dsp::drives::Drive1981NeuralBindings,2> drive;
    std::array<dsp::drives::ProteinNeuralBindings,2> protein;
};
Identity identityFromA() noexcept;
Identity identityFromB() noexcept;
}
