#pragma once
#include <array>

namespace reloaded::dsp::timefx::late::mac::arithmetic {
using FourTapBlocks=std::array<std::array<float,32>,4>;
// OWN finite/disjoint value graph, derived from the retained64 A outputs.
// Output and the four input blocks are exclusive/disjoint; FPCR is RN0/FZ1.
// Constants retain their observed bits; each declared product/sum rounds32.
// L and28 R values split all products/adds. Only R[7,15,23,31] fuse the first
// product with the rounded second product. No initial +0 addition is present.
// No descriptor, index, producer/cold/control state or FPCR is modified.
void mixATapBlocks32(float* output,const FourTapBlocks&,bool rightChannel) noexcept;
} // namespace reloaded::dsp::timefx::late::mac::arithmetic
