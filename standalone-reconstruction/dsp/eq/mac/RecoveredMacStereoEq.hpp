#pragma once
#include "RecoveredMacEqCore.hpp"

namespace reloaded::dsp::eq::mac {
struct StereoEqSourceState;
void constructStereoEqCold(StereoEqSourceState&) noexcept;
// Dedicated Mac lifecycle sidecar. The existing PE audio POD and ABI are intact.
// Stage flags cannot be inferred from cutoff values during constructor/prepare.
struct StereoEqSourceState {
    ::reloaded::dsp::eq::StereoEqState audio{};
    std::array<StageBypassFlags,3> stageBypass{};
    StereoEqSourceState() noexcept;
};

void constructEqBankCold(EqBankState&,StageBypassFlags&) noexcept;
void prepareEqBankSource48k(EqBankState&,const StageBypassFlags&) noexcept;
void resetEqBankSource(EqBankState&,const StageBypassFlags&) noexcept;
void setEqBankParameters(const EqBankParameters&,EqBankState&,StageBypassFlags&,bool force=false) noexcept;
void processEqBankBlock32(float* left,float* right,EqBankState&) noexcept;

// Physical native controls, fixed graph rate48k. Caller controls/preserves FPCR;
// these leaf APIs never set it. New lifecycle/transition proof is still pending.
// Construction is cold once; prepare preserves previous model targets/type,
// stage flags, ring indices/delays and the source's existing lifecycle state.
void prepareStereoEq48k(const StereoEqParameters&,StereoEqSourceState&) noexcept;
void setStereoEqParameters(const StereoEqParameters&,StereoEqSourceState&) noexcept;
void processStereoEqBlock32(float* left,float* right,StereoEqSourceState&) noexcept;
void resetStereoEqSource(StereoEqSourceState&) noexcept;
namespace detail {
// Forceful source callback primitives; normal setters filter unchanged targets.
void requestBypass(bool,BypassFade&) noexcept;
void requestSelection(std::int32_t,EqComboState&) noexcept;
}
}
