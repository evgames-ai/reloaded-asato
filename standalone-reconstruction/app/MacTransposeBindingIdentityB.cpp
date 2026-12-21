#include "MacTransposeBindingIdentity.h"
#include <stdexcept>
namespace reloaded::app::transpose_identity_test {
Identity bindingFromB() {
    contracts::ParameterCatalog catalogue;contracts::PresetDocument document;
    if(!document.createDefaults(catalogue).wasOk())throw std::runtime_error("OWN identity model B rejected");
    const auto p=nativeParametersFromPreset(document);return {p.transposeProfile,p.transposeCosineProviders};
}
}
