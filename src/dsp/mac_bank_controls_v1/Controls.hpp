#pragma once
#include "../mac_room_composition_v1/BankPrework.hpp"
#include "../mac_cab_v1/Channel.hpp"

namespace reloaded::dsp::experimental::mac_bank_controls_v1 {
namespace cab=::reloaded::dsp::experimental::mac_cab_v1;
namespace comp=::reloaded::dsp::experimental::mac_room_composition_v1;

// SAME-owner semantic view of Q=U+bankOffset+40, not a Source layout/ABI.
// prework.first/second are the Channel's actual two IRState owners. bank is
// its actual ChannelBankState. cachedPan/stereoActive are the SAME mutable
// owners referenced by ChannelBankPrepareControls.panCurrent/stereoActive.
// amplitude(Q234) and polarity(Q230) are distinct physical caches; prepare
// computes its aggregate without writing these caches. They have explicit
// caller-provided initial values, not implicit/native cold seeds.
struct BankControlState {
    const comp::BankPreworkState& prework;
    cab::ChannelBankState& bank;
    float& cachedPan;
    std::uint8_t& stereoActive;
    float& amplitude;
    float& polarity;
};

// Selected-CF directly installed callback bodies: bank0 entries177c1b4,
//177c290,177c350,177c358,177c434,177c510,177c5c4 and the two captured
// bank-specific copies. Input is the physical callback value, not a public
// parameter projection. Seven outer records remain the actual prework owners.
//
// Fanouts0/3/4 update child ScalarRecords0/1/2 FIRST then SECOND. Each visit
// ORs dirty with oldRequested!=value; reads transitionSamples(Source L30),
// writes remaining=N only if dirty && N!=0 && mode==0; always copies requested
// and writes (value-current)/(N?UCVTF32(N):1). mode/current/remaining are read
// only on their actual arms. No child callback, IRdirty/readiness/grid or
// microphone-integer mutation occurs here; actual child prework does that.
bool microphone(const BankControlState&,float value) noexcept;
bool distance(const BankControlState&,float value) noexcept;
bool position(const BankControlState&,float value) noexcept;

// Affine uses FMA(value,3d4ccccd,be99999a), current-system __exp10f, then
// amplitude cache store. Phase stores (FRINTA(value)>0?-1:+1) in polarity.
// Both compare the shared target with one actual fused FMSUB before a
// separately rounded FMUL target. A changed target is stored BEFORE fresh
// Fs/ms loads and the floor/fmod32/round count. Current is never snapped.
bool affine(const BankControlState&,float value) noexcept;
bool phase(const BankControlState&,float value) noexcept;

// Pan first stores cachedPan raw bits, then the captured pan helper. Stereo
// loads the old byte, writes FRINTA(value)>0 only when changed, and ALWAYS
// runs that helper. Stereo ignores cachedPan and preserves cachedPanGains.
// Mono schedules preRight/merge before reading pan, writes both polynomial
// caches before panL/R scheduling. Every changed target precedes its timing.
bool pan(const BankControlState&,float value) noexcept;
bool stereo(const BankControlState&,float value) noexcept;

// Finite reached arithmetic is OWN admission; earlier stores remain on false.
// Finite negative Fs/ms follow the actual graph, with no positivity clamp.
// Raw copied-but-unused fields need not be finite (e.g. pan on stereo arm).
// Initialized accessible disjoint typed owners, stable administrative views,
// RN/noFZ/no traps, normal conforming math, no reentry/concurrent writers or
// interposition are premises. No errno/FP-status/native runtime equivalence.
// A false result must stop the composing traversal; no rollback or retry.
//
// Binding owns ONLY registration/latch and a view of these references. It
// does not seed/duplicate records, caches, gains, IRs, assets or defaults.
// Its address and all referents/table identities stay stable through dispatch
// and the captured supportProbe. No native ABI/lifetime/factory is supplied.
// The caller separately establishes the ChannelPrepare/Channel joins above;
// view() exposes their identities without a const_cast or state mirror.
class Binding final {
public:
    explicit Binding(BankControlState state) noexcept:state_(state) {}
    Binding(const Binding&)=delete;
    Binding& operator=(const Binding&)=delete;
    Binding(Binding&&)=delete;
    Binding& operator=(Binding&&)=delete;
    bool install() noexcept;
    bool supported() const noexcept {return installed_&&!failed_;}
    const BankControlState& view() const noexcept {return state_;}
private:
    static void mic(void*,float) noexcept;
    static void amp(void*,float) noexcept;
    static void panValue(void*,float) noexcept;
    static void dist(void*,float) noexcept;
    static void pos(void*,float) noexcept;
    static void polarityValue(void*,float) noexcept;
    static void stereoValue(void*,float) noexcept;
    static bool support(const void*) noexcept;
    BankControlState state_;
    bool installed_=false,failed_=false;
};
} // namespace reloaded::dsp::experimental::mac_bank_controls_v1
