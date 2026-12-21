#pragma once
#include "RecoveredTapEstimator.hpp"

namespace reloaded::dsp::timefx::tape::tap {
// One state belongs to one originalmvc::TapTempoControl instance. The bottom
// bar and metronome both target global tapTempoBpm; the pedal targets delayTempo.
struct GuiTapState {
    float minimumBpm=40.f,maximumBpm=240.f;
    TapEstimatorState estimator{};
    bool historyWithinOracleDomain=true;
};
struct GuiTapEvent {
    float intervalMilliseconds=-1.f,beatsPerMinute=0.f;
    bool publish=false,historyRestarted=false,withinOracleDomain=true;
};
// Logical source reset retains reserved array bytes. It also restores the
// domain marker. No allocation, clock query, GUI property write or gesture.
void resetGuiTap(GuiTapState&) noexcept;
// Explicit signed millisecond clock. Normal intervals10..2000 are inclusive;
// duplicate/backwards/short/long gaps start a fresh one-tap history. First tap
// does not publish. Non-finite arithmetic never publishes and is not silently
// reset. withinOracleDomain exposes source CRT reporter paths not executed by
// our private oracle; it staysfalse until a source or explicit reset.
GuiTapEvent tapGuiAtMilliseconds(GuiTapState&,std::int64_t now) noexcept;
GuiTapEvent tapGuiAt100ns(GuiTapState&,std::int64_t unixTicks) noexcept;
// Pure mathematical suffix141af9eaf..141afa431. Requires count0..7 and already
// prepared delta/history. Public for reproducible qualification, not GUI use.
float guiTapNumericalStep(TapEstimatorState&,std::int64_t now,std::int64_t duration,bool& withinDomain) noexcept;
}
