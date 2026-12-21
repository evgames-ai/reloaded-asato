#pragma once
#include <cstdint>

namespace reloaded::dsp::timefx::tape {

// Partial OWN profile: checked Mac leaves cover the selected core primitives,
// caller input mono bands, six stereo Tone Biquads, mono gains, nine shared stereo
// gains, supplied saturation outer arithmetic
// and the supplied-value wow/flutter leaf. The selected supplied-time affine
// uses Mac FMA in the existing normal/forced controller updater. Supplied head
// time uses the Mac scalar graph with the unchanged OWN four-head loop/targets.
// Supplied sync ratio*60000 then /tempo uses the eligible Mac cache-write path;
// OWN tempo/note selection, dirty/mode cadence and cold seeds stay unchanged.
// The three supplied modulation filter designs 6/8/4 reuse the shared Mac
// coefficient graph. Shape/curves/gain producers, modulation tables, separate
// scales, descriptor delivery, startup, preparation and cold seeds keep their
// PE/OWN policy; native inputs/library binding remain unqualified.
enum class TapeProcessingProfile : std::uint8_t { windowsPe,experimentalMacPrimitives };
struct TapeProcessingContext {
    TapeProcessingProfile profile=TapeProcessingProfile::windowsPe;
    bool valid=true;
    bool requiresPrepare=false;
};

// Metadata-only profile preparation. PE has no new FP/rate restriction;
// experimental Mac requires Apple ARM64,48k and inherited FPCR0/FZ1.
// These functions never prepare or reset any numerical Tape state.
bool prepareTapeProcessing(TapeProcessingProfile,float rate,TapeProcessingContext&) noexcept;
bool tapeProcessingSupported(const TapeProcessingContext&) noexcept;
bool validateTapeProcessing(TapeProcessingContext&) noexcept;
void rejectTapeProcessing(TapeProcessingContext&) noexcept;
// A changed profile by snapshot must be rejected before another profile's
// automatic prepare. A declared owner/Native/Adapter prepare may establish it.
bool requestTapeProcessingProfile(TapeProcessingProfile,TapeProcessingContext&) noexcept;

struct TapeGateState;
struct TapeWowFlutterState;
struct TapeSourceBand;
struct TapeStereoBand;
struct TapeFractionalReader;
// Typed OWN adapters used by the real partial core. No Source offset/stride
// reinterpretation. Each physical numerical leaf keeps its validated bytes.
// Band keeps its original separate PE/OWN scale after the Mac Biquad, then
// uses the checked semantic Mac gain view. Earlier Biquad/scale writes may
// remain when the gain rejects; the same context propagates that refusal.
// Live/exclusive audio32, state and context are distinct caller-owned objects.
// OWN ring/table capacities only; no native defaults/data/ABI admission. No
// prepare/rebind or FP scope. False preserves audio/state and latches context;
// earlier core feedback/gate effects and later failures stay outside this seam.
bool processTapeMacWowFlutterBlock32(float*,TapeWowFlutterState&,TapeProcessingContext&) noexcept;
bool processTapeMacGateBlock32(float*,TapeGateState&,TapeProcessingContext&) noexcept;
bool processTapeMacCoreBandBlock32(float*,TapeSourceBand&,TapeProcessingContext&) noexcept;
// Three caller Tone bands retain order2->1->0. This typed pair composes the
// accepted transactional Biquad L -> publish/OWN scale L -> Biquad R ->
// publish/OWN scale R -> one supplied-field Mac stereo gain. The same semantic
// gain bridge serves input and the five suffix owners; it advances once per pair
// and preserves target/Fs/ms. False latches the
// context and preserves earlier channel/band/caller prefixes. No eager R check,
// scale/gain guard, numerical prepare/reset, FP scope or PE fallback. True does
// not certify scale/gain finitude, native producers, preparation or cold.
bool processTapeMacStereoBandBlock32(float*,float*,TapeStereoBand&,TapeProcessingContext&) noexcept;
bool readTapeMacHeadBlock32(float*,TapeFractionalReader&,TapeProcessingContext&) noexcept;

} // namespace reloaded::dsp::timefx::tape
