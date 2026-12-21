#pragma once
#include "RecoveredAmpCombo.hpp"
#include "RecoveredAmpParameter.hpp"

namespace reloaded::dsp::amps {
// Exact native registry order at145ecfcd0, metadata56/handler64.
enum class AmpParameterId:std::uint32_t {
    cleanVolume,cleanBass,cleanCut,cleanMaster,cleanOutput,
    crunchGain,crunchMaster,crunchTreble,crunchMiddle,crunchBass,crunchPresence,crunchEq,crunchOutput,
    leadMaster,leadPresence,leadBright,leadShift,leadGain,leadBass,leadMid,leadTreble,leadVolume,leadOutput,ampSelect
};
struct AutomatedAmpComboState {
    AmpComboState processor {};
    std::array<AmpParameterRamp,24> parameters {};
    AmpParameterRamp crunchMaster {},leadMaster {};
    D30Controls cleanControls {};
    StarControls crunchControls {};
    LeadControls leadControls {};
    std::array<float,3> outputDecibels {};
};
// Composition of recovered processor, parameter primitive and static binding
// order1405a2e20. No full original module lifecycle/wet-dry/host parity claim.
void prepareAutomatedAmpCombo(float internalSampleRate,const D30Controls&,const StarControls&,
    const LeadControls&,const std::array<float,3>& outputDecibels,unsigned model,unsigned leadPath,
    AutomatedAmpComboState&) noexcept;
// Native units: continuous knobs0..1; Eq0/1/2; Bright/Shift0/1; Output dB;
// ampSelect0..2. Call only for actual incoming parameter events.
void setAutomatedAmpParameter(AmpParameterId,float nativeValue,AutomatedAmpComboState&) noexcept;
void processAutomatedAmpComboBlock32(float* samples,AutomatedAmpComboState&) noexcept;
}
