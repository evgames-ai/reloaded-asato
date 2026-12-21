#include "RecoveredTapEstimator.hpp"
#include "RecoveredTapMath.hpp"
#include "RecoveredTapSquare.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape::tap {
namespace {
std::int64_t signedBits(std::uint64_t u) noexcept {std::int64_t i;std::memcpy(&i,&u,8);return i;}
std::int64_t delta(std::int64_t a,std::int64_t b) noexcept {return signedBits(static_cast<std::uint64_t>(a)-static_cast<std::uint64_t>(b));}
std::int64_t truncateSquared(float x) noexcept {
    if(!std::isfinite(x)||x>=0x1p63f||x< -0x1p63f)return INT64_MIN;
    return static_cast<std::int64_t>(x);
}
float weight(float difference,float variance) noexcept {
    const float exponent=(tapSquare(difference)*-.5f)/variance;
    const float numerator=tapExp(exponent);
    return numerator/std::sqrt(variance*6.2831855f);
}
constexpr std::array<float,21> noteRatios{
    .0416666679084301f,.0625f,.0833333358168602f,.09375f,.125f,.1666666716337204f,
    .1875f,.25f,.3333333432674408f,.375f,.5f,.6666666865348816f,.75f,1.0f,
    1.3333333730697632f,1.5f,2.0f,2.6666667461395264f,3.0f,4.0f,6.0f};
}
void resetTapEstimator(TapEstimatorState& s) noexcept {s.count=0;s.intervalMilliseconds=0;s.variance=0;}
float tapIntervalAtMilliseconds(TapEstimatorState& s,std::int64_t now) noexcept {
    if(s.count==8){for(unsigned i=0;i<7;++i){s.timestamps[i]=s.timestamps[i+1];s.weights[i]=s.weights[i+1];}--s.count;}
    std::int64_t duration=now;
    if(s.count)duration=delta(now,s.timestamps[s.count-1]);
    if(s.count&&(static_cast<std::uint64_t>(duration)-10u)>1990u)resetTapEstimator(s);
    const auto previous=s.count;
    s.timestamps[previous]=now;
    if(previous==0){s.weights[0]=0;++s.count;return -1.0f;}
    if(previous==1){s.intervalMilliseconds=static_cast<float>(duration);s.variance=s.intervalMilliseconds*.3f;
        s.weights[1]=tapExp(-.5f/s.variance)/std::sqrt(s.variance*6.2831855f);++s.count;return s.intervalMilliseconds;
    }
    s.weights[previous]=weight(static_cast<float>(duration)-s.intervalMilliseconds,s.variance);++s.count;
    float sum=0,estimate=0;const float reciprocal=1.0f/static_cast<float>(previous);
    for(unsigned j=0;j<previous;++j){const auto i=s.count-1-j;
        const float w=(1.8f-(static_cast<float>(j)*.8f)*reciprocal)*s.weights[i];
        estimate=estimate+static_cast<float>(delta(s.timestamps[i],s.timestamps[i-1]))*w;
        sum=sum+w;
    }
    s.intervalMilliseconds=estimate/sum;
    std::uint64_t squared=0;
    for(unsigned j=0;j<previous;++j){const auto i=s.count-1-j;
        const float d=static_cast<float>(delta(s.timestamps[i],s.timestamps[i-1]))-s.intervalMilliseconds;
        squared+=static_cast<std::uint64_t>(truncateSquared(tapSquare(d)));
    }
    const float variance=static_cast<float>(signedBits(squared))/static_cast<float>(previous-1);
    s.variance=variance<.2f?.2f:variance;
    return s.intervalMilliseconds;
}
float tapIntervalAt100ns(TapEstimatorState& s,std::int64_t ticks) noexcept {return tapIntervalAtMilliseconds(s,ticks/10000);}
void applyTapeTapInterval(TapeTapControllerState& s,float interval) noexcept {
    if(!(interval>0))return;
    if(s.syncMode==0){s.dirty|=static_cast<std::uint8_t>(interval!=s.freeMilliseconds);s.freeMilliseconds=interval;return;}
    const float tempo=s.syncMode==1?s.hostTempo:s.panelTempo;
    if(!(tempo>0))return;
    float distance=std::fabs(interval-s.syncedMilliseconds);std::int32_t best=0;
    const float beat=60000.0f/tempo;
    for(std::int32_t i=0;i<21;++i){const float d=std::fabs(interval-beat*noteRatios[i]);if(d<distance){distance=d;best=i;}}
    s.dirty|=static_cast<std::uint8_t>(s.note!=best);s.note=best;
}
float tapTapeCallbackAtMilliseconds(TapEstimatorState& e,TapeTapControllerState& c,std::int64_t now) noexcept {
    const float result=tapIntervalAtMilliseconds(e,now);applyTapeTapInterval(c,result);return result;
}
bool guiTapHasEstimate(float interval) noexcept {return interval>0.0f;}
float guiTapBeatsPerMinute(float interval,float minimum,float maximum) noexcept {
    const float value=60000.0f/interval;
    // VMINSS/VMAXSS return the second operand on equality or unordered input.
    float bounded=minimum;if(!(minimum>value))bounded=maximum<value?maximum:value;
    float result=maximum;if(!(bounded>maximum))result=minimum>bounded?minimum:bounded;
    return result;
}
} // namespace reloaded::dsp::timefx::tape::tap
