#pragma once
#include "RecoveredCabRoom.hpp"

namespace reloaded::dsp::cab {
inline constexpr unsigned customMicrophone=10;
struct CustomIRPayload {
    std::array<float,impulseLength> forward{};
    bool available=false; // Native ownership metadata, not an original DSP flag.
};
struct CustomCabState {
    CabRoomState core;
    std::array<std::array<CustomIRPayload,3>,2> impulses;
    std::array<std::array<bool,3>,2> selectedCustom{};
    CabRoomParameters parameters;
    bool prepared=false;
};
// Exact6149a0: copy/reverse1024 forward floats, with no normalization or trim.
// Source and destination must be disjoint. This leaf preserves all32-bit words.
void renderCustomImpulse(const std::array<float,impulseLength>& forward,
                         std::array<float,impulseLength>& reversed) noexcept;
// Complete cabinet/Room math with the source CustomIR selection/update path.
// Parameters use the existing contract, accepting microphone10 in this API.
// Fresh native ownership starts with zeroed custom buffers, as in612380; an
// unpopulated CustomIR selection is therefore silent, never a stock substitute.
// Heap state,48kHz, exactly32frames. No allocation/file access in process.
bool prepareCustomCab48k(CustomCabState&,const CabRoomParameters&) noexcept;
bool setCustomCabParameters(CustomCabState&,const CabRoomParameters&) noexcept;
// Source60fda0/60ece0: IDs0..2 are left cab0..2,3..5 right cab0..2.
// The same mono1024-float payload feeds both convolver channels. This is the
// DSP payload boundary: file decoding/resampling policy is not claimed here.
// Rejects nonfinite input as an explicit native boundary check, before mutation.
bool setCustomCabImpulse(CustomCabState&,unsigned id,
                         const std::array<float,impulseLength>& forward) noexcept;
void processCustomCabBlock32(float* left,float* right,CustomCabState&) noexcept;
} // namespace reloaded::dsp::cab
