#pragma once

#include "../dsp/NativeSignalPath.hpp"

namespace reloaded::app
{
// Application-side derived controls from PE1404a3930/1404a4610:
// CabStereoL/R = DoublerActive || selectedModeStereo. The mode is logical:
// MonoLeft, MonoRight and StereoSummed select mono; StereoDual selects stereo.
// It must not be inferred here from the physical device's channel count.
// The DSP receives already-derived controls; the saved preset stays intact.
inline dsp::NativeSignalParameters nativeParametersForInputRouting (
    dsp::NativeSignalParameters snapshot, bool monoInput) noexcept
{
    snapshot.monoInput = monoInput;
    const bool stereo = snapshot.doublerActive || ! monoInput;
    for (auto& mic : snapshot.cabinet.mic) mic.stereo = stereo;
    return snapshot;
}
} // namespace reloaded::app
