#pragma once
#include <cstdint>
namespace reloaded::midi::storage {
// Original1403e0390, used by scanner141883530/constructor140491840 on the
// complete supplied path string. No case/slash/Unicode/path normalization.
// Non-null, NUL-terminated UTF8 input; result is the original raw64bit key.
std::uint64_t originalPresetPathKeyUtf8(const char*) noexcept;
}
