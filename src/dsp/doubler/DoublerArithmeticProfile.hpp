#pragma once
#include <cstdint>

namespace reloaded::dsp::doubler {

// OWN arithmetic selection only. experimentalMacPost is deliberately partial:
// detector, adaptive proposal/search, external mute and lifecycle remain legacy.
enum class DoublerArithmeticProfile : std::uint8_t {
    windowsPe = 0,
    experimentalMacPost = 1
};
constexpr bool validDoublerArithmeticProfile(DoublerArithmeticProfile p) noexcept {
    if (p == DoublerArithmeticProfile::windowsPe) return true;
#if defined(__APPLE__) && defined(__aarch64__)
    return p == DoublerArithmeticProfile::experimentalMacPost;
#else
    return false; // Never silently run PE for a requested Mac profile.
#endif
}

} // namespace reloaded::dsp::doubler
