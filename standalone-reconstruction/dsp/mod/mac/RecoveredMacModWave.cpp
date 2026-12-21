#include "RecoveredMacModWave.hpp"
#include "shape0/LocalShape0Wave.hpp"
#include <cmath>

namespace reloaded::dsp::mod::mac {
bool sampleMacModWaveWithSine(float source,ModCosineWaveState& state,float& output,
                              ModWaveSine32 sine) noexcept {
    if(!sine||!std::isfinite(source)||source<-2.f||source>2.f
       ||!std::isfinite(state.phaseOffset)||state.phaseOffset<-2.f||state.phaseOffset>2.f
       ||!std::isfinite(state.previousPhase)||state.previousPhase<0.f||state.previousPhase>1.f
       ||!std::isfinite(state.warp)||state.warp<=-1.f||state.warp>=1.f
       ||!std::isfinite(state.split)||state.split<=0.f||state.split>=1.f
       ||state.invert>255u)return false;
    local_wave::PhaseHistory history{state.phase,state.previousPhase,state.wrap};
    const float phase=local_wave::normalizePhase(source,state.phaseOffset,history);
    state.phase=history.phase;state.previousPhase=history.previous;state.wrap=history.wrap;
    const float warped=local_wave::warpPhase(phase,state.warp);
    const float normalized=local_wave::splitPhase(warped,state.split);
    const float angle=local_shape0::affineAngle(normalized);
    if(!std::isfinite(angle))return false;
    const float supplied=sine(angle);
    if(!std::isfinite(supplied)||supplied<-1.f||supplied>1.f||state.invert>255u)return false;
    const float result=local_shape0::affineOutput(supplied,static_cast<std::uint8_t>(state.invert));
    if(!std::isfinite(result))return false;
    output=result;return true;
}
bool sampleMacModWave(float source,ModCosineWaveState& state,float& output) noexcept {
    return sampleMacModWaveWithSine(source,state,output,&::sinf);
}
}
