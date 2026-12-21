// The wrapper has no allocator replacement, fixture, spies or product branch.
#if !defined(B_INPUT_TEST_SPY) || (B_INPUT_TEST_SPY!=0 && B_INPUT_TEST_SPY!=1)
#error "B_INPUT_TEST_SPY must be explicit for each private wrapper target"
#endif
#include "../dsp/timefx/late/mac/RecoveredMacReverbProcessing.cpp"

namespace reverb_b_input_test {
using Context=::reloaded::dsp::timefx::late::ReverbProcessingContext;
bool finalPair(float* left,float* right,float* mono,std::uint8_t* state,Context& context) noexcept {
    return ::reloaded::dsp::timefx::late::mac::filterBInputPair32(left,right,mono,state,context);
}
bool algorithm(float* left,float* right,std::uint8_t* state,Context& context) noexcept {
    return ::reloaded::dsp::timefx::late::mac::algorithmB32(left,right,state,context);
}
}
