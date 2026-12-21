#include "RecoveredMacD30Model.hpp"

namespace reloaded::dsp::amps::mac {
namespace {
// Existing OWN float32 literals retain their original PE extraction provenance.
// Every coefficient is also bound statically to the Mac965a selected loader
// paths by d30-mac-model-binding-v1. No PE implementation TU is linked here.
#include "../D30ModelData.inc"
}

const D30ModelData& macD30ModelData() noexcept {return modelData;}

} // namespace reloaded::dsp::amps::mac
