#include "RecoveredModInitialSelection.hpp"
#include "RecoveredModChorusLifecycle.hpp"
#include <cmath>

namespace reloaded::dsp::mod {
namespace {
bool prepareSourceInitial(const ModMonoControls& controls,
                          ModMonoState& state,ModClockState& clock,bool useMac) noexcept {
    const auto c=controls; // The caller may pass state.controls.
    if(!std::isfinite(c.rate)||!std::isfinite(c.intensity)||!std::isfinite(c.mode)
       ||!std::isfinite(c.outputDb)||!std::isfinite(c.bypass)
       ||c.rate<0.f||c.rate>1.f||c.intensity<0.f||c.intensity>1.f
       ||(c.mode!=0.f&&c.mode!=1.f&&c.mode!=2.f)
       ||c.outputDb<-24.f||c.outputDb>24.f||(c.bypass!=0.f&&c.bypass!=1.f))return false;

    if(useMac){if(!prepareModMonoMac(48000.f,c,state))return false;}
    else prepareModMono(48000.f,c,state);
    prepareModChorusSourceSelected(48000.f,c.rate,c.intensity,c.outputDb,
        c.mode==2.f?1u:0u,state.chorus,clock);

    // Cold outer requested/current default0, then prepare's one-hot snap
    // (Mac16d62d4..6350; PE60b1ed..b297), before public force7→12→2→9.
    state.currentModel=state.requestedModel=state.modelPending=0;
    state.modelFadeTiming={48000.f,50.f};
    state.modelFade={{{1.f,1.f,0.f},{0.f,0.f,0.f}}};

    // The queued native setter began at constructor Mode0. Force snaps
    // target/current and clears dirty/remaining, but preserves increment.
    // In the retained Mode2 snapshot that increment is2, not0. Derive it via
    // the existing source setters, rather than assigning an observed value.
    auto& mode=state.publicParameters[static_cast<unsigned>(ModMonoParameter::mode)];
    mode=amps::AmpParameterRamp{};mode.mode=1;
    amps::setAmpParameterTarget(mode,c.mode);
    float delivered=0.f;amps::resetAmpParameterToTarget(mode,delivered);
    if(useMac)return requestModModeMac(delivered,state);
    requestModMode(delivered,state); // Independent implementation, no original callback.
    return true;
}
}
bool prepareModMonoSourceInitial48k(const ModMonoControls& c,ModMonoState& s,ModClockState& clock) noexcept {
    return prepareSourceInitial(c,s,clock,false);
}
bool prepareModMonoSourceInitialMac48k(const ModMonoControls& c,ModMonoState& s,ModClockState& clock) noexcept {
    return prepareSourceInitial(c,s,clock,true);
}
}
