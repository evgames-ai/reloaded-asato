#pragma once

namespace reloaded::dsp::amps::mac {

struct StarMasterCurrent {
    float nativeCurrent=0.f;
    float compensationDecibels=0.f;
};

// Current delivery16c5894..16c59a0, source-static/OWNED tests only. Unlike the
// frozen PHYSICAL Mapping v1 API, this accepts ANY FINITE current without a
// clamp. nativeCurrent preserves its raw float bits, including negative0 and
// slight <0/>1 values emitted by the96-step smoother. Below0 extrapolates the
// first segment; above1 returns the final y=0. FMUL before FDIV, no FMA.
// NaN/Inf input => false, output wholly unchanged (own guard). Finite extreme
// negative input can overflow the source arithmetic to -Inf dB; this is not
// masked/rejected and does NOT admit such a value into the neural core.
// No exp10f/linear gain, ramp, callback, native7 mutation or full amp prepare.
bool starMasterFromFiniteCurrent(float current,StarMasterCurrent& output) noexcept;

} // namespace reloaded::dsp::amps::mac
