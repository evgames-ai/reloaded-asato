#pragma once
#include "RecoveredMacTapeReciprocal.hpp"
#include <array>

namespace reloaded::dsp::timefx::tape::mac {
using Block32=std::array<float,32>;
using SixGroups=std::array<Float4,6>;
struct NetworkModel {
    std::array<SixGroups,2> firstInput;
    std::array<SixGroups,4> firstRecurrent,secondInput,secondRecurrent;
    std::array<Float4,4> betweenStages;
    Float4 finalProjection;
    std::array<std::array<Float4,4>,2> auxiliary;
    std::array<std::array<Float4,8>,2> bias;
};
struct NetworkState {std::array<Float4,2> A,B;};
struct NetworkInputs32 {Block32 X,D,Z;};
static_assert(sizeof(NetworkModel)==452*sizeof(float));
static_assert(sizeof(NetworkState)==16*sizeof(float));

// Pure OWN fixed32-frame kernel,not Source ABI/arena or a factory. All fields
// supplied explicitly,finite binary32 (including gradual subnormals). Apple
// ARM64,FPCR exactly0/FZ1 inherited without writes. Nonfinite intermediate,
// e0 rejection or invalid context/field returnsfalse without publishing ANY
// state/output. FPSR may accrue. No allocation,reset,default,provider fallback.
// Input blocks are copied by value. Thus output may be the caller block from
// which an input was copied. Model,state andoutput are live distinct/exclusive
// OWN objects;invalid object lifetime/concurrent mutation is unsupported.
// Staging is a failure transaction,not atomic publication between threads.
bool processNetwork32(const NetworkModel&,NetworkInputs32,
                      Block32& output,NetworkState& state) noexcept;
}
