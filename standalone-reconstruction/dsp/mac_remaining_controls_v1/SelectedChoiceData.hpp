#pragma once
#include <array>
#include <bit>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_remaining_controls_v1::selected_data {
// All three indices in the captured roomSize range [0,2]. No extent or
// interpretation outside these separately qualified data words is implied.
inline constexpr std::array<float,3> decayChoices{
    std::bit_cast<float>(0x3dcccccdu),std::bit_cast<float>(0x3f000000u),
    std::bit_cast<float>(0x3f800000u)};
// Historical initial R30 lanes BEFORE16a5da4 overwrites them. The actual
// descriptor upper bound is2 in mac_public_controls_v1/SelectedDescriptors.
inline constexpr std::array<std::uint32_t,4> r30NumericWords{0x3f800000u,0x00000000u,0x3f800000u,0x00000000u};
}
