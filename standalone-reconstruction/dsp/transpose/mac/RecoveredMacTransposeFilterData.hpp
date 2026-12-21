#pragma once
#include "transpose/RecoveredTransposePrimitives.hpp"
#include <array>
#include <cstdint>
#include <cstring>
namespace reloaded::dsp::transpose::mac {
// Current-CF static data transfer only: Root24-word map, not full cold/prepare.
// These are local initialization values, not final values after opaque
// callbacks/global prepare. No signed-original/runtime equivalence is claimed.
// The four reader reset words are NOT filter floats and do not appear here.
inline constexpr std::array<std::uint32_t,4> transposeRootWords{{0xbec7c5c2u, 0xbf8e39d9u, 0xbfd4db32u, 0xbffb14bfu}};
inline constexpr std::array<std::array<std::uint32_t,5>,4> transposeCoefficientWords{{
    {{0x3c17a2beu, 0x3c97a2beu, 0x3c17a2beu, 0xbff1e00du, 0x3f6d3a46u}},
    {{0x3c0e03bau, 0x3c8e03bau, 0x3c0e03bau, 0xbfe28747u, 0x3f4deec9u}},
    {{0x3c076ffdu, 0x3c876ffdu, 0x3c076ffdu, 0xbfd80989u, 0x3f388a12u}},
    {{0x3c042036u, 0x3c842036u, 0x3c042036u, 0xbfd2c13du, 0x3f2dc47du}},
}};
inline void selectRecoveredTransposeFilterData(TransposeFilterBank& bank) noexcept {
    static_assert(sizeof(float)==sizeof(std::uint32_t),"binary32 storage required");
    for(unsigned i=0;i<4;++i) {
        std::memcpy(&bank.roots[i],&transposeRootWords[i],4);
        auto& b=bank.stages[i];const auto& w=transposeCoefficientWords[i];
        std::memcpy(&b.b0,&w[0],4);std::memcpy(&b.b1,&w[1],4);std::memcpy(&b.b2,&w[2],4);
        std::memcpy(&b.a1,&w[3],4);std::memcpy(&b.a2,&w[4],4);
    }
    // Preserve z1/z2, bank/stage reserved cells and all other owners.
}
} // namespace reloaded::dsp::transpose::mac
