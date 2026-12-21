#include "RecoveredGuiTap.hpp"
#include "RecoveredTapMath.hpp"
#include "RecoveredTapSquare.hpp"
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape::tap {
namespace {
std::int64_t signedBits(std::uint64_t word) noexcept {std::int64_t result;std::memcpy(&result,&word,8);return result;}
std::int64_t delta(std::int64_t a,std::int64_t b) noexcept {return signedBits(std::uint64_t(a)-std::uint64_t(b));}
std::int64_t cvttss2si(float x) noexcept {
    if(!std::isfinite(x)||x>=0x1p63f||x< -0x1p63f)return INT64_MIN;
    return static_cast<std::int64_t>(x);
}
float square(float x,bool& qualified) noexcept {
    qualified=qualified&&(x==0.f||(std::isfinite(x)&&std::fabs(x)>=0x1p-20f&&std::fabs(x)<=2000.f));
    return tapSquare(x);
}
float exponential(float x,bool& qualified) noexcept {qualified=qualified&&tapExpWithinNumericDomain(x);return tapExp(x);}
}
void resetGuiTap(GuiTapState& state) noexcept {resetTapEstimator(state.estimator);state.historyWithinOracleDomain=true;}
float guiTapNumericalStep(TapEstimatorState& s,std::int64_t now,std::int64_t duration,bool& qualified) noexcept {
    const auto previous=s.count;s.timestamps[previous]=now;
    if(previous==0){s.weights[0]=0.f;s.intervalMilliseconds=-1.f;++s.count;return -1.f;}
    if(previous==1) {
        s.intervalMilliseconds=float(duration);s.variance=s.intervalMilliseconds*.3f;
        const float reciprocal=1.f/std::sqrt(s.variance*6.2831855f);
        const float e=exponential(-.5f/s.variance,qualified);
        s.weights[1]=reciprocal*e;++s.count;return s.intervalMilliseconds;
    }
    const float exponent=(square(float(duration)-s.intervalMilliseconds,qualified)*-.5f)/s.variance;
    const float e=exponential(exponent,qualified);
    const float reciprocal=1.f/std::sqrt(s.variance*6.2831855f);
    s.weights[previous]=e*reciprocal;++s.count;
    float sum=0.f,estimate=0.f;
    for(unsigned j=0;j<previous;++j) {
        const auto i=s.count-1-j;
        const float w=(1.8f-(float(j)*.8f)/float(previous))*s.weights[i];
        estimate=estimate+float(delta(s.timestamps[i],s.timestamps[i-1]))*w;
        sum=sum+w;
    }
    s.intervalMilliseconds=estimate/sum;
    std::uint64_t squared=0;
    for(unsigned j=0;j<previous;++j) {
        const auto i=s.count-1-j;
        const float d=float(delta(s.timestamps[i],s.timestamps[i-1]))-s.intervalMilliseconds;
        squared+=std::uint64_t(cvttss2si(square(d,qualified)));
    }
    const float variance=float(signedBits(squared))/float(previous-1);
    s.variance=variance<.2f?.2f:variance;
    return s.intervalMilliseconds;
}
GuiTapEvent tapGuiAtMilliseconds(GuiTapState& state,std::int64_t now) noexcept {
    auto& s=state.estimator;GuiTapEvent event;
    if(s.count==8){for(unsigned i=0;i<7;++i){s.timestamps[i]=s.timestamps[i+1];s.weights[i]=s.weights[i+1];}--s.count;}
    const auto duration=s.count?delta(now,s.timestamps[s.count-1]):now;
    if(s.count&&(std::uint64_t(duration)-10u)>1990u){resetGuiTap(state);event.historyRestarted=true;}
    event.intervalMilliseconds=guiTapNumericalStep(s,now,duration,state.historyWithinOracleDomain);
    const bool validBounds=std::isfinite(state.minimumBpm)&&std::isfinite(state.maximumBpm)&&state.minimumBpm>0.f&&state.maximumBpm>=state.minimumBpm;
    event.publish=validBounds&&std::isfinite(event.intervalMilliseconds)&&guiTapHasEstimate(event.intervalMilliseconds);
    if(event.publish)event.beatsPerMinute=guiTapBeatsPerMinute(event.intervalMilliseconds,state.minimumBpm,state.maximumBpm);
    event.withinOracleDomain=state.historyWithinOracleDomain;
    return event;
}
GuiTapEvent tapGuiAt100ns(GuiTapState& state,std::int64_t ticks) noexcept {return tapGuiAtMilliseconds(state,ticks/10000);}
}
