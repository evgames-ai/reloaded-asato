#include "RecoveredTapeDelayLifecycle.hpp"
#include "RecoveredTapeControls.hpp"
#include "RecoveredTapeLifecycle.hpp"
#include "../../amps/RecoveredAmpPower.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::tape {
namespace {
template<class T>T get(const void* object,unsigned offset) noexcept {
    T value;std::memcpy(&value,static_cast<const std::uint8_t*>(object)+offset,sizeof(value));return value;
}
template<class T>void put(void* object,unsigned offset,T value) noexcept {
    std::memcpy(static_cast<std::uint8_t*>(object)+offset,&value,sizeof(value));
}
void prepareGain(SourceGain20& gain,float rate,float target) noexcept {
    gain.sampleRate=rate;
    //57ed70 may retain the old target within its1e-5 tolerance. Snap that
    //result, not an unconditionally assigned new ideal target. Keep its time.
    setTapeSourceGainTarget(gain,target);snapTapeSourceGain(gain);
}
void prepareFilter(ModulationFilter& filter,float rate) noexcept {
    filter.sampleRate=rate;
    const auto c=makeRecoveredFilterCoefficients(static_cast<RecoveredFilterType>(filter.type),
        filter.frequency,filter.q,filter.gain,rate);
    std::memcpy(filter.coefficients.data(),&c,sizeof(c));filter.history.fill(0.f);
}
void prepareBand(TapeSourceBand& band,float rate) noexcept {
    prepareGain(band.gain,rate,amps::pow10ForAudio(get<float>(&band,0x128)*.05f));
    prepareFilter(band.filter,rate);
}
void prepareBand(TapeStereoBand& band,float rate) noexcept {
    prepareGain(band.gain,rate,amps::pow10ForAudio(get<float>(&band,0x128)*.05f));
    for(auto& filter:band.filters)prepareFilter(filter,rate);
}
void resetBand(TapeSourceBand& band) noexcept {
    snapTapeSourceGain(band.gain);band.filter.history.fill(0.f);
}
void resetBand(TapeStereoBand& band) noexcept {
    snapTapeSourceGain(band.gain);
    for(auto& filter:band.filters)filter.history.fill(0.f);
}
void clearAlignmentStorage(TapeDelayState& dsp) noexcept {
    //61dae0 clears storage only; latency and latencyIndex are retained.
    for(auto& ring:dsp.latencyRings)ring.fill(0.f);
}
}
bool prepareTapeDelayExisting(TapeDelayObject& object,TapeSaturationArena& arena,float rate) noexcept {
    auto& dsp=object.dsp;
    if(!canPrepareTapeCoreNoAllocation(dsp.core,rate))return false;
    put(&object,0x31a4,rate);
    const auto mix=recoveredTapeMixTargets(dsp.mix);
    prepareGain(dsp.delayedDry,rate,mix[0]);prepareGain(dsp.wet,rate,mix[1]);
    const auto bypass=get<std::uint8_t>(&dsp,0x2248);
    prepareGain(dsp.bypassDry,rate,float(bypass));prepareGain(dsp.input,rate,float(bypass==0));
    prepareBand(dsp.inputFilters.bands[1],rate);prepareBand(dsp.inputFilters.bands[0],rate);
    //The guard above is shared with this callee; preceding writes are all
    //outside the core and cannot invalidate it under the single-owner API.
    (void)prepareTapeCoreNoAllocation(dsp.core,arena,rate);
    for(int band=2;band>=0;--band)prepareBand(dsp.tone[band],rate);
    prepareGain(dsp.driveCompensation,rate,amps::pow10ForAudio(get<float>(&object,0x5b0)*.05f));
    prepareGain(dsp.polarity,rate,std::round(get<float>(&object,0x5f0))>0.f?-1.f:1.f);
    clearAlignmentStorage(dsp);
    put(&object,0x3b0,std::uint16_t(0x0101));
    put(&object,0x3160,get<std::uint64_t>(&object,0x3158));
    put(&object,0x3178,get<std::uint64_t>(&object,0x3170));
    put(&object,0x3188,std::uint64_t(0));put(&object,0x3190,std::uint64_t(0));
    put(&object,0x31a8,std::uint8_t(1));return true;
}
void resetTapeDelaySource(TapeDelayObject& object,TapeSaturationArena& arena) noexcept {
    auto& dsp=object.dsp;
    resetBand(dsp.inputFilters.bands[1]);resetBand(dsp.inputFilters.bands[0]);
    resetTapeCoreSource(dsp.core,arena);
    for(int band=2;band>=0;--band)resetBand(dsp.tone[band]);
    snapTapeSourceGain(dsp.driveCompensation);snapTapeSourceGain(dsp.polarity);
    snapTapeSourceGain(dsp.bypassDry);snapTapeSourceGain(dsp.input);
    snapTapeSourceGain(dsp.delayedDry);snapTapeSourceGain(dsp.wet);
    clearAlignmentStorage(dsp);
}
}
