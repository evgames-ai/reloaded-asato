#pragma once
#include "NativeParameterBinding.h"
namespace reloaded::app::transpose_identity_test {
struct Identity {
    dsp::transpose::TransposeProcessingProfile profile;
    std::array<dsp::transpose::mac::CosineProvider,2> providers;
};
Identity bindingFromA();
Identity bindingFromB();
}
