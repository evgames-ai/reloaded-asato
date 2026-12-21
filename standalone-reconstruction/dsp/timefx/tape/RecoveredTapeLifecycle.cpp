#include "RecoveredTapeLifecycle.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
float parameter(const std::uint8_t* bytes,std::size_t offset) noexcept {
    float value;std::memcpy(&value,bytes+offset,sizeof(value));return value;
}
void clearGateEnvelope(TapeGateState& gate) noexcept {
    gate.fastPower=0.f;gate.slowPower=0.f;gate.envelope=0.f;
}
void clearModulationRing(TapeWowFlutterState& wow) noexcept {
    wow.writeIndex=0;
    std::fill_n(wow.ring,wow.ringSize,0.f);
}
void clearEchoBuffers(TapeCoreState& core) noexcept {
    std::fill_n(core.ring.samples,static_cast<std::size_t>(core.ring.size),0.f);
    core.feedback.fill(0.f);
}
//587330 preserves the existing handler/filter configuration and gain time.
void prepareBand(TapeSourceBand& band,float rate) noexcept {
    band.gain.sampleRate=rate;
    setTapeSourceGainTarget(band.gain,amps::pow10ForAudio(parameter(band.parameters.data(),0x128)*.05f));
    snapTapeSourceGain(band.gain);
    auto& filter=band.filter;filter.sampleRate=rate;
    const auto c=makeRecoveredFilterCoefficients(static_cast<RecoveredFilterType>(filter.type),
        filter.frequency,filter.q,filter.gain,rate);
    std::memcpy(filter.coefficients.data(),&c,sizeof(c));filter.history.fill(0.f);
}
bool validPrepare(const TapeCoreState& core,float rate) noexcept {
    if(!(rate>=22050.f&&rate<=96000.f)||!std::isfinite(rate)||core.ring.sampleRate!=rate)return false;
    const auto count=32-static_cast<std::int32_t>((rate*-2500.f)*.001f);
    if(!core.ring.samples||core.ring.size!=count||core.ring.writeIndex<0||core.ring.writeIndex>=count)return false;
    const auto& wow=core.modulation;
    if(!wow.ring||wow.ringSize==0||wow.ringSize>tapeModulationRingSize||
       !(wow.model.shape>=0.f&&wow.model.shape<=1.f))return false;
    for(const auto* reader:core.readers)
        if(!reader||reader->ring!=&core.ring||!std::isfinite(reader->upTime)||!std::isfinite(reader->downTime)||
           !(reader->upTime>0.f&&reader->downTime>0.f))return false;
    return true;
}
}
bool canPrepareTapeCoreNoAllocation(const TapeCoreState& core,float rate) noexcept {
    return validPrepare(core,rate);
}
bool prepareTapeCoreNoAllocation(TapeCoreState& core,TapeSaturationArena& arena,float rate) noexcept {
    if(!canPrepareTapeCoreNoAllocation(core,rate))return false;
    (void)arena; //61e190 defers network reconditioning to the next dirty audio block.
    clearGateEnvelope(core.gate);
    //142184830 preserves both table indices while resetting phases/points/filter histories.
    prepareTapeModulationModel(core.modulation.model,rate);
    clearModulationRing(core.modulation);
    auto& sat=core.saturation;
    sat.dirty=(sat.dirty&0xffffff00u)|1u;
    sat.wet.sampleRate=rate;sat.startupBlocks=0;
    setTapeSourceGainTarget(sat.wet,0.f);snapTapeSourceGain(sat.wet);
    sat.dry.sampleRate=rate;setTapeSourceGainTarget(sat.dry,1.f);snapTapeSourceGain(sat.dry);
    prepareBand(core.filters.bands[1],rate);prepareBand(core.filters.bands[0],rate);
    for(unsigned index=0;index<4;++index){
        auto& reader=*core.readers[index];reader.sampleRate=rate;reader.sampleRateCopy=rate;
        reader.upCoefficient=1.f/(rate*reader.upTime);
        reader.downCoefficient=index==0?1.f/(rate*reader.downTime):1.f/(reader.downTime*reader.sampleRateCopy);
    }
    for(auto& head:core.heads){
        head.level=parameter(head.parameters.data(),0x30);head.pan=parameter(head.parameters.data(),0x70);
        //60d8f0 updates targets/remaining; it does not snap either current gain.
        setTapeHeadPanAndLevel(head,head.pan,head.level);
    }
    clearEchoBuffers(core);return true;
}
void resetTapeCoreSource(TapeCoreState& core,TapeSaturationArena& arena) noexcept {
    (void)arena;
    clearEchoBuffers(core);
    clearGateEnvelope(core.gate);clearModulationRing(core.modulation);
    auto& follower=core.saturation.follower;
    follower.rate=60.f;follower.envelope=0.f;
    setTapeSaturationFollowerTimes(follower,follower.attackMilliseconds,follower.releaseMilliseconds);
    for(int index=1;index>=0;--index){
        auto& band=core.filters.bands[index];snapTapeSourceGain(band.gain);band.filter.history.fill(0.f);
    }
    for(auto& head:core.heads){snapTapeSourceGain(head.left);snapTapeSourceGain(head.right);}
}
}
