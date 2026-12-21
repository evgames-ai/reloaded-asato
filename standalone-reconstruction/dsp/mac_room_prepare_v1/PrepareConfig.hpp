#pragma once

namespace reloaded::dsp::experimental::mac_room_prepare_v1 {
// One caller-owned configuration object shared by base and wide preparation.
// The aliases in those views do not require a conversion or temporary copy.
// Hook writes remain visible through either view of this same object.
struct PrepareConfig {float sampleRate;};
} // namespace reloaded::dsp::experimental::mac_room_prepare_v1
