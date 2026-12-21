#pragma once
// Test-only numerical reference. The SAME OWN A64 Mono implementation is
// invoked on two independently initialized states, not the shared production
// Stereo helper and never original code. Intermediate exception/publication
// order is outside the finite/disjoint numeric comparison.
#include "amps/mac/MacMonoGainOwnedA64.hpp"
#include "timefx/tape/RecoveredTapePrimitives.hpp"
#include <array>
#include <cstring>
#include <stdexcept>
namespace tape_gain_test {
inline void stereo(float* left,float* right,reloaded::dsp::timefx::tape::SourceGain20& source) {
    std::array<float,3> l{{source.current,source.target,source.remaining}},r=l;
    ownedMacMonoGain::process(left,l.data());
    ownedMacMonoGain::process(right,r.data());
    if(std::memcmp(l.data(),r.data(),sizeof(l))!=0)
        throw std::runtime_error("independent L/R gain endpoints disagree");
    std::memcpy(&source.current,&l[0],4);
    std::memcpy(&source.remaining,&l[2],4);
}
} // namespace tape_gain_test
