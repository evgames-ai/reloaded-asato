#pragma once
#include <array>
#include <cstdint>
// Test data copied by word from the independent Root transfer map, not output
// from preparation or the candidate processing leaf. No floating calculation.
namespace transpose_filter_expectation {
inline constexpr std::array<std::uint32_t,4> roots{{0xbec7c5c2u, 0xbf8e39d9u, 0xbfd4db32u, 0xbffb14bfu}};
inline constexpr std::array<std::array<std::uint32_t,5>,4> coefficients{{
    {{0x3c17a2beu, 0x3c97a2beu, 0x3c17a2beu, 0xbff1e00du, 0x3f6d3a46u}},
    {{0x3c0e03bau, 0x3c8e03bau, 0x3c0e03bau, 0xbfe28747u, 0x3f4deec9u}},
    {{0x3c076ffdu, 0x3c876ffdu, 0x3c076ffdu, 0xbfd80989u, 0x3f388a12u}},
    {{0x3c042036u, 0x3c842036u, 0x3c042036u, 0xbfd2c13du, 0x3f2dc47du}},
}};
}
