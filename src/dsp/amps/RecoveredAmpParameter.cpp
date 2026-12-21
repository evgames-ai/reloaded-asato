#include "RecoveredAmpParameter.hpp"
#include <cmath>

namespace reloaded::dsp::amps {
void setAmpParameterTarget(AmpParameterRamp& s,float target) noexcept {
    // VUCOMISS+JE treats unordered as equal for this one dirty comparison.
    const bool different=!std::isnan(target)&&!std::isnan(s.target)&&target!=s.target;
    s.dirty|=unsigned(different);
    if(s.dirty&&s.steps!=0&&s.mode==0)s.remaining=s.steps;
    s.target=target;
    s.increment=(target-s.current)/float(s.steps?s.steps:1u);
}
bool advanceAmpParameterBlock(AmpParameterRamp& s,float& emitted,bool callbackPresent) noexcept {
    if(!callbackPresent||!s.dirty)return false;
    float value;
    if(s.mode==0&&s.remaining!=0) {value=s.increment+s.current;--s.remaining;}
    else {value=s.target;s.dirty=0;s.remaining=0;}
    s.current=value;emitted=value;return true;
}
bool resetAmpParameterToTarget(AmpParameterRamp& s,float& emitted,bool callbackPresent) noexcept {
    if(!callbackPresent)return false;
    s.current=s.target;s.dirty=0;s.remaining=0;emitted=s.current;return true;
}
}
