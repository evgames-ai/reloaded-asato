#pragma once

namespace reloaded::dsp::compressor {

// Returned-value reconstruction of the scalar Windows CRT helper 0x1421960e4.
// Preserves its finite branches, lookup tables and binary32 operation order.
// This does not reproduce x86 floating-point status flags/exception behavior.
float crtTanh(float value) noexcept;

}
