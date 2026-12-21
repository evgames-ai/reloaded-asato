#include "RecoveredMacModClock.hpp"
#include "mod/RecoveredModClock.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace reloaded::dsp::mod::mac {
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559
              &&std::numeric_limits<float>::radix==2
              &&std::numeric_limits<float>::digits==24
              &&std::numeric_limits<float>::max_exponent==128);
static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559
              &&std::numeric_limits<double>::radix==2
              &&std::numeric_limits<double>::digits==53
              &&std::numeric_limits<double>::max_exponent==1024);

// Exact binary64 bits0x3f547ae147ae147b. Sync and C/Chorus note divide tempo
// directly; E/four-lane note multiplies a previously rounded reciprocal.
constexpr double periodScale=0x1.47ae147ae147bp-10;
constexpr std::int64_t noteTicks[]{2000,3000,4000,4500,6000,8000,9000,
    12000,16000,18000,24000,32000,36000,48000,64000,72000,96000,
    128000,144000,192000,288000};

bool positiveFinite(float value) noexcept {
    return std::isfinite(value)&&value>0.f;
}
bool positiveFinite(double value) noexcept {
    return std::isfinite(value)&&value>0.;
}

// Avoid an out-of-range C++ floating conversion. Under RN-even, values just
// beyond maxF32 but below its overflow midpoint still narrow to finite maxF32.
// Those edge values are handled explicitly; FP status effects are not modeled.
bool narrowFinite32(double value,float& result) noexcept {
    if(!std::isfinite(value))return false;
    constexpr float largest=0x1.fffffep+127f;
    constexpr double overflowMidpoint=0x1.ffffffp+127;
    if(value>double(largest)) {
        if(value>=overflowMidpoint)return false;
        result=largest;return true;
    }
    if(value<-double(largest)) {
        if(value<=-overflowMidpoint)return false;
        result=-largest;return true;
    }
    result=static_cast<float>(value);
    return std::isfinite(result);
}

bool truncateOffset(float value,std::int64_t& result) noexcept {
    // Comparing against double(INT64_MAX) would wrongly admit+2^63.
    if(!std::isfinite(value)||double(value)<-0x1p63||double(value)>=0x1p63)
        return false;
    result=static_cast<std::int64_t>(value); // In-range truncation toward zero.
    return true;
}
bool addTicks(std::int64_t a,std::int64_t b,std::int64_t& result) noexcept {
    constexpr auto low=std::numeric_limits<std::int64_t>::min();
    constexpr auto high=std::numeric_limits<std::int64_t>::max();
    if((b>0&&a>high-b)||(b<0&&a<low-b))return false;
    result=a+b;return true;
}
bool subtractTicks(std::int64_t a,std::int64_t b,std::int64_t& result) noexcept {
    constexpr auto low=std::numeric_limits<std::int64_t>::min();
    constexpr auto high=std::numeric_limits<std::int64_t>::max();
    if((b>0&&a<low+b)||(b<0&&a>high+b))return false;
    result=a-b;return true;
}
}

bool setMacModClockSynced(MacModClockState& state,std::uint32_t normalizedFlag,
                          const MacModClockPosition& position) noexcept {
    if(normalizedFlag>1u)return false;
    const auto previous=state.synced;
    if(previous==normalizedFlag)return true; // No other reads or state writes.
    if(previous>1u||!positiveFinite(state.sampleRate)
       ||!positiveFinite(state.tempo)||state.periodTicks<=0
       ||!std::isfinite(state.phaseOffset))return false;

    const double denominator=double(state.periodTicks)*periodScale;
    if(!positiveFinite(denominator))return false;
    const double frequency=state.tempo/denominator; // Direct division, not E note.
    float syncHertz;
    if(!narrowFinite32(frequency,syncHertz))return false;
    const float selected=normalizedFlag?syncHertz:state.freeHertz;
    if(!std::isfinite(selected))return false;
    const float increment=selected/state.sampleRate;
    if(!std::isfinite(increment))return false;

    float phase;
    if(normalizedFlag) {
        // A period near INT64_MAX may round to+2^63 in this F32 conversion;
        // validate the rounded PRODUCT before any conversion back to S64.
        const float period=static_cast<float>(state.periodTicks);
        const float product=period*state.phaseOffset;
        std::int64_t offset,withOffset,relative;
        if(!truncateOffset(product,offset)
           ||!addTicks(position.currentTicks,offset,withOffset)
           ||!subtractTicks(withOffset,position.seekOriginTicks,relative))return false;
        auto remainder=relative%state.periodTicks; // Positive divisor; no MIN/-1.
        if(remainder<0)remainder+=state.periodTicks;
        phase=static_cast<float>(double(remainder)/double(state.periodTicks));
    } else {
        const double seconds=position.seconds?*position.seconds:0.;
        if(!std::isfinite(seconds))return false;
        const double shifted=std::fma(seconds,double(state.freeHertz),double(state.phaseOffset));
        if(!std::isfinite(shifted))return false;
        const double fraction=shifted-std::floor(shifted);
        phase=static_cast<float>(fraction);
    }
    if(!std::isfinite(phase))return false;

    MacModClockState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.synced=normalizedFlag;candidate.syncHertz=syncHertz;
    candidate.phase=phase;candidate.increment=increment;
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool setMacModClockNoteIndex(MacModClockState& state,float privateIndex) noexcept {
    if(!std::isfinite(privateIndex))return false;
    const float rounded=std::round(privateIndex); // Ties away, independent of RN.
    if(rounded<0.f||rounded>20.f)return false;
    const auto index=static_cast<unsigned>(rounded); // Bounded, including-0->0.
    if(state.synced>1u||!positiveFinite(state.sampleRate)
       ||!positiveFinite(state.tempo))return false;

    const std::int64_t period=noteTicks[index];
    const double denominator=double(period)*periodScale;
    if(!positiveFinite(denominator))return false;
    const double reciprocal=1./denominator; // This rounding precedes multiply.
    if(!std::isfinite(reciprocal))return false;
    const double frequency=state.tempo*reciprocal;
    float syncHertz;
    if(!narrowFinite32(frequency,syncHertz))return false;
    const float selected=state.synced?syncHertz:state.freeHertz;
    if(!std::isfinite(selected))return false;
    const float increment=selected/state.sampleRate;
    if(!std::isfinite(increment))return false;

    MacModClockState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.periodTicks=period;candidate.syncHertz=syncHertz;
    candidate.increment=increment; // No float read or assignment of phase.
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool setMacModClockChorusNoteIndex(MacModClockState& state,float privateIndex) noexcept {
    if(!std::isfinite(privateIndex))return false;
    const float rounded=std::round(privateIndex); // Ties away, independent of RN.
    if(rounded<0.f||rounded>20.f)return false;
    const auto index=static_cast<unsigned>(rounded); // Bounded, including-0->0.
    if(state.synced>1u||!positiveFinite(state.sampleRate)
       ||!positiveFinite(state.tempo))return false;

    const std::int64_t period=noteTicks[index];
    const double denominator=double(period)*periodScale;
    if(!positiveFinite(denominator))return false;
    const double frequency=state.tempo/denominator; // C direct division, not E.
    float syncHertz;
    if(!narrowFinite32(frequency,syncHertz))return false;
    const float selected=state.synced?syncHertz:state.freeHertz;
    if(!std::isfinite(selected))return false;
    const float increment=selected/state.sampleRate;
    if(!std::isfinite(increment))return false;

    MacModClockState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.periodTicks=period;candidate.syncHertz=syncHertz;
    candidate.increment=increment; // No float read or assignment of phase.
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

bool refreshMacModClockChorusHertz(MacModClockState& state,float freeHertz) noexcept {
    if(state.synced>1u||!positiveFinite(state.sampleRate)
       ||!positiveFinite(state.tempo)||state.periodTicks<=0
       ||!std::isfinite(freeHertz))return false;
    const double denominator=double(state.periodTicks)*periodScale;
    if(!positiveFinite(denominator))return false;
    const double frequency=state.tempo/denominator;
    float syncHertz;
    if(!narrowFinite32(frequency,syncHertz))return false;
    const float increment=(state.synced?syncHertz:freeHertz)/state.sampleRate;
    if(!std::isfinite(increment))return false;

    MacModClockState candidate;
    std::memcpy(&candidate,&state,sizeof(state));
    candidate.freeHertz=freeHertz;candidate.syncHertz=syncHertz;
    candidate.increment=increment;
    std::memcpy(&state,&candidate,sizeof(state));return true;
}

namespace {
bool roundedTimelineOffset(std::int32_t frames,std::uint32_t tempoScale,
                           std::uint32_t rateScale,std::int64_t& result) noexcept {
    if(rateScale==0u)return false;
    const auto frameValue=static_cast<std::int64_t>(frames);
    const auto factor=static_cast<std::int64_t>(tempoScale);
    constexpr auto low=std::numeric_limits<std::int64_t>::min();
    constexpr auto high=std::numeric_limits<std::int64_t>::max();
    if(factor!=0&&((frameValue>0&&frameValue>high/factor)
                  ||(frameValue<0&&frameValue<low/factor)))return false;
    const auto product=frameValue*factor;
    const auto half=static_cast<std::int64_t>(rateScale/2u);
    std::int64_t adjusted;
    if(!addTicks(product,product<0?-half:half,adjusted))return false;
    result=adjusted/static_cast<std::int64_t>(rateScale); // Truncate toward zero.
    return true;
}

bool advanceTimeline32(MacModClockTimeline& timeline) noexcept {
    const auto sum=static_cast<std::int64_t>(timeline.offsetFrames)+32;
    if(sum<std::numeric_limits<std::int32_t>::min()
       ||sum>std::numeric_limits<std::int32_t>::max())return false;
    const auto next=static_cast<std::int32_t>(sum);
    if((static_cast<std::uint32_t>(next)&0xff000000u)==0u) {
        timeline.offsetFrames=next;return true;
    }
    std::int64_t rounded,newTicks,newFrames;
    if(!roundedTimelineOffset(next,timeline.tempoScale,timeline.rateScale,rounded)
       ||!addTicks(timeline.baseTicks,rounded,newTicks)
       ||!addTicks(timeline.baseFrames,static_cast<std::int64_t>(next),newFrames))return false;
    timeline.baseTicks=newTicks;timeline.baseFrames=newFrames;
    timeline.offsetFrames=0;return true;
}
}

void seedMacModClockColdNumericalState(MacModClockState& state,
                                       MacModClockTimeline& timeline) noexcept {
    MacModClockState clockCandidate;
    MacModClockTimeline timelineCandidate;
    std::memcpy(&clockCandidate,&state,sizeof(state));
    std::memcpy(&timelineCandidate,&timeline,sizeof(timeline));
    clockCandidate.sampleRate=48000.f;clockCandidate.tempo=120.;
    clockCandidate.freeHertz=0.f;clockCandidate.syncHertz=0.f;
    clockCandidate.phaseOffset=0.f;clockCandidate.synced=0u;
    clockCandidate.periodTicks=48000;clockCandidate.phase=0.f;
    clockCandidate.increment=0.f;
    timelineCandidate.rateScale=172800000u;timelineCandidate.tempoScale=345600000u;
    timelineCandidate.tempoDirty=1u;timelineCandidate.baseTicks=0;
    timelineCandidate.baseFrames=0;timelineCandidate.seekOriginTicks=0;
    timelineCandidate.offsetFrames=0;
    std::memcpy(&state,&clockCandidate,sizeof(state));
    std::memcpy(&timeline,&timelineCandidate,sizeof(timeline));
}

bool macModClockTimelineTicks(const MacModClockTimeline& timeline,
                              std::int64_t& result) noexcept {
    std::int64_t rounded,ticks;
    if(!roundedTimelineOffset(timeline.offsetFrames,timeline.tempoScale,
                              timeline.rateScale,rounded)
       ||!addTicks(timeline.baseTicks,rounded,ticks))return false;
    result=ticks;return true;
}

bool applyMacModClockContext32(MacModClockState& state,MacModClockTimeline& timeline,
                                const ModSourceClock* source) noexcept {
    MacModClockState clockCandidate;
    MacModClockTimeline timelineCandidate;
    std::memcpy(&clockCandidate,&state,sizeof(state));
    std::memcpy(&timelineCandidate,&timeline,sizeof(timeline));

    if(source&&source->resync) {
        std::int64_t rounded,baseMinusQuarter,newOrigin;
        // Do not obtain q through the ticks getter: free resync does not use
        // baseTicks+q, and that unused ordering could overflow independently.
        if(!roundedTimelineOffset(timelineCandidate.offsetFrames,
                                  timelineCandidate.tempoScale,
                                  timelineCandidate.rateScale,rounded)
           ||!subtractTicks(timelineCandidate.baseTicks,source->quarterTicks,baseMinusQuarter)
           ||!addTicks(baseMinusQuarter,rounded,newOrigin))return false;
        timelineCandidate.seekOriginTicks=newOrigin;
        if(clockCandidate.synced>1u||!std::isfinite(clockCandidate.phaseOffset))return false;

        float phase;
        if(clockCandidate.synced) {
            if(clockCandidate.periodTicks<=0)return false;
            std::int64_t current,relative;
            if(!addTicks(timelineCandidate.baseTicks,rounded,current)
               ||!subtractTicks(current,newOrigin,relative))return false;
            const float period=static_cast<float>(clockCandidate.periodTicks);
            const float product=period*clockCandidate.phaseOffset;
            std::int64_t offset,shifted;
            if(!truncateOffset(product,offset)||!addTicks(relative,offset,shifted))return false;
            auto remainder=shifted%clockCandidate.periodTicks;
            if(remainder<0)remainder+=clockCandidate.periodTicks;
            phase=static_cast<float>(double(remainder)/double(clockCandidate.periodTicks));
        } else {
            if(!std::isfinite(clockCandidate.freeHertz)||!std::isfinite(source->seconds))return false;
            const double shifted=std::fma(source->seconds,double(clockCandidate.freeHertz),
                                          double(clockCandidate.phaseOffset));
            if(!std::isfinite(shifted))return false;
            const double fraction=shifted-std::floor(shifted);
            phase=static_cast<float>(fraction);
        }
        if(!std::isfinite(phase))return false;
        clockCandidate.phase=phase; // Every resync pulse, even unchanged origin.
    }

    if(source) {
        const double hostTempo=source->bpm;
        if(!std::isfinite(hostTempo))return false;
        const double tempo=hostTempo<1.?1.:(hostTempo>1000.?1000.:hostTempo);
        bool refresh=timelineCandidate.tempoDirty!=0u;
        if(!refresh) {
            if(!std::isfinite(clockCandidate.tempo))return false;
            refresh=clockCandidate.tempo!=tempo;
        }
        if(refresh) {
            std::int64_t newTicks,newFrames;
            if(!macModClockTimelineTicks(timelineCandidate,newTicks)
               ||!addTicks(timelineCandidate.baseFrames,
                           static_cast<std::int64_t>(timelineCandidate.offsetFrames),newFrames))
                return false;
            const double scaled=tempo*2880000.;
            if(!positiveFinite(scaled))return false;
            const double roundedScale=std::round(scaled); // FCVTAU positive ties away.
            if(!std::isfinite(roundedScale)||roundedScale<0.||roundedScale>=0x1p32)return false;
            const auto tempoScale=static_cast<std::uint32_t>(roundedScale);

            if(clockCandidate.synced>1u||!positiveFinite(clockCandidate.sampleRate)
               ||clockCandidate.periodTicks<=0)return false;
            const double denominator=double(clockCandidate.periodTicks)*periodScale;
            if(!positiveFinite(denominator))return false;
            const double frequency=tempo/denominator; // BPM refresh is DIRECT.
            float syncHertz;
            if(!narrowFinite32(frequency,syncHertz))return false;
            const float selected=clockCandidate.synced?syncHertz:clockCandidate.freeHertz;
            if(!std::isfinite(selected))return false;
            const float increment=selected/clockCandidate.sampleRate;
            if(!std::isfinite(increment))return false;

            timelineCandidate.baseTicks=newTicks;timelineCandidate.baseFrames=newFrames;
            timelineCandidate.offsetFrames=0;timelineCandidate.tempoDirty=0u;
            timelineCandidate.tempoScale=tempoScale;
            clockCandidate.tempo=tempo;clockCandidate.syncHertz=syncHertz;
            clockCandidate.increment=increment;
        }
    }

    // Qualified internal callbacks have no scalar effects in this projection;
    // the due internal frame event therefore adds no extra numeric state step.
    if(!advanceTimeline32(timelineCandidate))return false;
    std::memcpy(&state,&clockCandidate,sizeof(state));
    std::memcpy(&timeline,&timelineCandidate,sizeof(timeline));return true;
}
} // namespace reloaded::dsp::mod::mac
