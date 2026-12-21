#include "RecoveredMacModTremoloClock.hpp"
#include "../RecoveredModClock.hpp"
#include <cmath>
#include <cstring>
#include <limits>

namespace reloaded::dsp::mod::mac {
namespace {
bool subtract(std::int64_t a,std::int64_t b,std::int64_t& out) noexcept {
    constexpr auto low=std::numeric_limits<std::int64_t>::min();
    constexpr auto high=std::numeric_limits<std::int64_t>::max();
    if((b>0&&a<low+b)||(b<0&&a>high+b))return false;
    out=a-b;return true;
}
void projectPhaseToClock(const ModTremoloCoreState& core,MacModClockState& clock) noexcept {
    std::memcpy(&clock.phase,&core.voice.phase,sizeof(float));
    std::memcpy(&clock.increment,&core.voice.increment,sizeof(float));
}
}
bool setMacModPreparedClockSynced(MacModClockState& state,const MacModClockTimeline& timeline,
    float value,const ModSourceClock* source,MacModSyncPhaseOrder order) noexcept {
    if(!std::isfinite(value)||(order!=MacModSyncPhaseOrder::tremolo&&order!=MacModSyncPhaseOrder::chorus))return false;
    const auto flag=value>.5f?1u:0u;
    if(flag==state.synced)return true;
    MacModClockPosition position{0,0,source?&source->seconds:nullptr};
    if(flag){
        if(!macModClockTimelineTicks(timeline,position.currentTicks))return false;
        if(order==MacModSyncPhaseOrder::chorus){
            if(!subtract(position.currentTicks,timeline.seekOriginTicks,position.currentTicks))return false;
        }else position.seekOriginTicks=timeline.seekOriginTicks;
    }
    return setMacModClockSynced(state,flag,position);
}
bool prepareMacModTremoloClock48k(const ModTremoloCoreState& core,MacModTremoloClockRuntime& state) noexcept {
    if(core.depthTiming.sampleRate!=48000.f||!std::isfinite(core.frequency)
       ||!std::isfinite(core.voice.phase)||!std::isfinite(core.voice.increment))return false;
    MacModTremoloClockRuntime next;std::memset(&next,0,sizeof(next));
    seedMacModClockColdNumericalState(next.clock,next.timeline);
    // The E free callback and the existing C refresh have the same DIRECT
    // finite graph. Reuse arithmetic, never C storage or its note graph.
    if(!refreshMacModClockChorusHertz(next.clock,core.frequency)
       ||!setMacModClockNoteIndex(next.clock,13.f))return false;
    if(std::memcmp(&next.clock.increment,&core.voice.increment,sizeof(float))!=0)return false;
    std::memcpy(&next.clock.phase,&core.voice.phase,sizeof(float));
    std::memcpy(&state,&next,sizeof(state));return true;
}
bool setMacModTremoloClockHertz(float value,ModTremoloCoreState& core,MacModTremoloClockRuntime& state) noexcept {
    if(!refreshMacModClockChorusHertz(state.clock,value))return false;
    core.frequency=value;core.voice.increment=state.clock.increment;return true;
}
bool setMacModTremoloClockSync(float value,ModTremoloCoreState& core,MacModTremoloClockRuntime& state,
    const ModSourceClock* source) noexcept {
    if(!std::isfinite(value))return false;
    if((value>.5f?1u:0u)==state.clock.synced)return true;
    if(!setMacModPreparedClockSynced(state.clock,state.timeline,value,source,MacModSyncPhaseOrder::tremolo))return false;
    core.voice.phase=state.clock.phase;core.voice.increment=state.clock.increment;return true;
}
bool setMacModTremoloClockNote(float value,ModTremoloCoreState& core,MacModTremoloClockRuntime& state) noexcept {
    if(!setMacModClockNoteIndex(state.clock,value))return false;
    core.voice.increment=state.clock.increment;return true;
}
bool beginMacModTremoloClockBlock(ModTremoloCoreState& core,MacModTremoloClockRuntime& state,
    const ModSourceClock* source) noexcept {
    projectPhaseToClock(core,state.clock);
    if(!applyMacModClockContext32(state.clock,state.timeline,source))return false;
    core.voice.phase=state.clock.phase;core.voice.increment=state.clock.increment;
    core.voice.reportedPhase=state.clock.phase;return true;
}
bool processMacModTremoloClockedBlock32(float* samples,ModTremoloCoreState& core,
    MacModTremoloClockRuntime& state,const ModSourceClock* source) noexcept {
    if(!samples||!beginMacModTremoloClockBlock(core,state,source))return false;
    const bool result=processModTremoloCoreMacWaveBlock32(samples,core);
    projectPhaseToClock(core,state.clock);return result;
}
}
