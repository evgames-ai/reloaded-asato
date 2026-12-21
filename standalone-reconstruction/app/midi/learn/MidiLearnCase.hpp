#pragma once
#include "RecoveredMidiLearn.hpp"
#include <cstring>

namespace reloaded::midi::learn::reference {
constexpr unsigned maximumSteps=16;
struct Step {
    std::int64_t timestamp=0;
    std::uint32_t operation=0,byteCount=0;
    std::array<std::uint8_t,8> bytes{};
};
static_assert(sizeof(Step)==24);
struct Case {
    LearnTarget target;
    double unitsPerSecond=48000.;
    std::uint32_t flags=7; // active, stop-after, allow-multiple, keep-target
    std::uint8_t threshold=1;
    std::array<std::uint8_t,3> reserved{};
    std::uint32_t stepCount=0,reserved2=0;
    std::array<Step,maximumSteps> steps{};
};
static_assert(sizeof(Case)==432);
struct Output {
    std::uint32_t complete=0,active=0,historyCount=0,removalCount=0;
    std::int64_t lastTimestamp=std::numeric_limits<std::int64_t>::min();
    Route candidate;
    std::array<Message,5> history{};
    std::array<RemovalRule,6> removals{};
};
static_assert(sizeof(Output)==320);
inline LearnOptions options(const Case& c){
    LearnOptions o;o.unitsPerSecond=c.unitsPerSecond;o.ccThreshold=c.threshold;
    o.stopAfterLearning=(c.flags&2)!=0;o.allowMultipleBindings=(c.flags&4)!=0;
    o.keepExistingTargetBindings=(c.flags&8)!=0;return o;
}
inline Output portableStep(const Step& step,const Case& c,LearnState& s){
    LearnResult r;
    if(step.operation==2)setMidiLearnActive(false,s);
    else if(step.operation==3)setMidiLearnActive(true,s);
    else if(step.operation==4){auto t=s.target;t.kind=static_cast<TargetKind>(step.bytes[0]);std::memcpy(&t.value,&step.byteCount,4);setMidiLearnTarget(t,s);}
    else if(step.operation==5)beginMidiLearn(c.target,s);
    else r=processMidiLearn(step.operation==1?nullptr:step.bytes.data(),step.byteCount,step.timestamp,s);
    Output out;out.complete=r.complete;out.active=s.active;out.historyCount=s.historyCount;
    out.lastTimestamp=s.lastTimestamp;out.removalCount=r.removalCount;out.candidate=r.candidate;
    for(unsigned i=0;i<s.historyCount;++i)out.history[i]=s.history[i];out.removals=r.removals;return out;
}
}
