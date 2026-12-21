#pragma once
#include <array>
#include <cstddef>
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::amps::mac {

// OWNED raw scalar layout from the bounded prepared965a static review. No
// commercial object or pointer is stored/reused here. ownerBytes are opaque,
// never dereferenced; callback ownership and dispatch belong to the caller.
// These defaults are an own initializer, NOT a Mac constructor/prepare port.
struct alignas(8) StarParameter64 {
    std::uint32_t mode=0;
    float declaredDefault=0.f,minimum=0.f,maximum=1.f,skew=1.f;
    std::array<std::byte,4> reserved14{};
    std::array<std::byte,16> ownerBytes{};
    float target=0.f;
    std::uint8_t dirty=1;
    std::array<std::byte,3> reserved2d{};
    std::uint32_t steps=0,remaining=0;
    float increment=0.f,current=0.f;
};
static_assert(std::is_standard_layout_v<StarParameter64>
              && std::is_trivially_copyable_v<StarParameter64>);
static_assert(sizeof(StarParameter64)==64 && alignof(StarParameter64)==8);
static_assert(offsetof(StarParameter64,mode)==0x00
              && offsetof(StarParameter64,declaredDefault)==0x04
              && offsetof(StarParameter64,minimum)==0x08
              && offsetof(StarParameter64,maximum)==0x0c
              && offsetof(StarParameter64,skew)==0x10
              && offsetof(StarParameter64,reserved14)==0x14
              && offsetof(StarParameter64,ownerBytes)==0x18
              && offsetof(StarParameter64,target)==0x28
              && offsetof(StarParameter64,dirty)==0x2c
              && offsetof(StarParameter64,reserved2d)==0x2d
              && offsetof(StarParameter64,steps)==0x30
              && offsetof(StarParameter64,remaining)==0x34
              && offsetof(StarParameter64,increment)==0x38
              && offsetof(StarParameter64,current)==0x3c);

// Static-source transcription of16a5f34, with own finite guards. Requires the
// old target/current/increment and new target finite. Rejects a nonfinite
// computed increment before ANY mutation. Returns true for an accepted setter,
// including a duplicate target; dirty duplicates restart remaining=steps.
// Does not clamp/range/skew/quantize, clear stale remaining, or coalesce events.
bool setStarParameter64Target(StarParameter64&,float finiteTarget) noexcept;

// One processing tick, not one sample. Only mode==0 AND remaining>0 adds
// FADD(current,increment); no FMA/clamp. steps is NOT read by advance. The tick
// after remaining reaches0 emits the exact target and clears dirty/remaining.
// callbackPresent=false or dirty0 preserves all64B and emitted. No pointer is
// called. On a mutating path, own guards reject nonfinite operational fields
// or result before mutation; false means no emission, including guard failure.
bool advanceStarParameter64(StarParameter64&,float& emitted,
                            bool callbackPresent=true) noexcept;

// Copies target->current, dirty0, remaining0, then emits. Preserves increment,
// steps, mode, metadata and ALL opaque bytes. callback absent is a no-op.
// Own finite guard of target/current/increment rejects before mutation.
bool forceStarParameter64(StarParameter64&,float& emitted,
                          bool callbackPresent=true) noexcept;

// Qualification is source-static + OWNED A64 transcription, not new original
// runtime parity. Inherits FPCR; exception flags/full amp are outside scope.
} // namespace reloaded::dsp::amps::mac
