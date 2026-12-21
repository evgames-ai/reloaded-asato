#pragma once
#include <cstdint>
#include <type_traits>

namespace reloaded::dsp::mod { struct ModSourceClock; }

namespace reloaded::dsp::mod::mac {
// OWN logical storage only: no constructor, defaults, timer or native ABI.
// The caller initializes every byte (including padding) and owns exclusive,
// live storage for each call. Unused fields are preserved without FP reads.
struct MacModClockState {
    float sampleRate;
    double tempo;
    float freeHertz,syncHertz,phaseOffset;
    std::uint32_t synced;
    std::int64_t periodTicks;
    float phase,increment;
};
// OWN scalar timeline only, without timer pointers, queues or member defaults.
struct MacModClockTimeline {
    std::uint32_t rateScale,tempoScale;
    std::uint8_t tempoDirty;
    std::int64_t baseTicks,baseFrames,seekOriginTicks;
    std::int32_t offsetFrames;
};
struct MacModClockPosition {
    std::int64_t currentTicks,seekOriginTicks;
    const double* seconds; // Free phase only; null means0, else readable/live.
};
static_assert(std::is_standard_layout_v<MacModClockState>
              &&std::is_trivially_copyable_v<MacModClockState>);
static_assert(std::is_standard_layout_v<MacModClockTimeline>
              &&std::is_trivially_copyable_v<MacModClockTimeline>);
static_assert(std::is_standard_layout_v<MacModClockPosition>
              &&std::is_trivially_copyable_v<MacModClockPosition>);

// true means accepted, including unchanged0/1 (zero state writes and no
// unrelated validation). false preserves every state byte. Changed sync uses
// direct tempo/denominator, then selectedF32/Fs. Synced phase reads ticks only;
// free phase reads seconds only and uses one FMA64 before floor/subtract.
// Only the selected branch needs freeHertz/position fields; phaseOffset is
// needed by either changed phase. Checked offset/add/sub reject S64 overflow.
// C/Chorus comparison is narrower: BOTH (current+offset)-seekOrigin and
// (current-seekOrigin)+offset intermediates must be representable S64. This
// API guards the first ordering only; no raw integer producer/ABI is inferred.
bool setMacModClockSynced(MacModClockState&,std::uint32_t normalizedFlag,
                          const MacModClockPosition&) noexcept;

// E/four-lane group's private note graph. Float index rounds ties away, then
// must be0..20. Uses reciprocal
// FIRST, then tempo multiplication. Preserves phase bits exactly; no position,
// phaseOffset or old period/phase/syncHertz read is required. freeHertz is read
// only if the existing normalized flag selects it. No public index mapping.
bool setMacModClockNoteIndex(MacModClockState&,float privateIndex) noexcept;

// C/Chorus group's distinct private note graph: DIRECT F64 tempo/denominator,
// then F32 narrowing and selectedF32/FsF32. Same bounded index/table/used-field
// guards and phase-bit preservation as the E API above; no position access.
// It does not replace the E reciprocal-then-multiply graph or map public IDs.
bool setMacModClockChorusNoteIndex(MacModClockState&,float privateIndex) noexcept;

// C's per-block refresh: store the current free frequency and recompute the
// DIRECT sync frequency and selected increment even when context BPM is equal.
// Phase is preserved bit for bit. false preserves every state byte. This is
// numerical storage, not the private Rate callback or a public parameter map.
bool refreshMacModClockChorusHertz(MacModClockState&,float freeHertz) noexcept;

// Writes only the explicit cold NUMERIC seed, preserving padding. Caller owns
// live, fully byte-initialized, mutually disjoint clock/timeline storage. This
// is not a commercial constructor, public/default mapper or prepare routine.
void seedMacModClockColdNumericalState(MacModClockState&,MacModClockTimeline&) noexcept;

// Signed rounded offset product plus baseTicks; output changes only on success.
// Only rateScale/tempoScale/baseTicks/offsetFrames are interpreted. The result
// storage is separate from the timeline. No clock FP fields are inspected.
bool macModClockTimelineTicks(const MacModClockTimeline&,std::int64_t& result) noexcept;

// Stage BOTH objects; false preserves every byte. Used context is immutable,
// live and disjoint from both objects. playing is never read. Null/no-rollover
// interprets only offsetFrames. Resync uses OLD clock/timeline on EVERY pulse:
// origin=(baseTicks-quarterTicks)+roundedOldOffset; synced phase uses
// (oldCurrentTicks-origin)+phaseOffsetTicks, then normalized signed remainder.
// Free phase uses one FMA64. Only afterward, dirty/changed finite host BPM
// (clamped1..1000) rebases, updates rounded tempoScale and DIRECT frequency.
// Clean/equal host BPM skips frequency refresh and unrelated FP guards.
// Final+32 step rebases iff its S32 value has any bits24..31 set. No external
// registration: the qualified ordinary internal callbacks have no scalar
// effect in this numerical projection. No LFO rendering or phase advance.
bool applyMacModClockContext32(MacModClockState&,MacModClockTimeline&,
                                const ModSourceClock*) noexcept;

// Admitted numeric model: IEEE binary32/binary64, RN-even operations/narrowing,
// no-fast-math and contraction disabled except explicit std::fma. Inherits FP
// controls; never sets/clears FPCR/FPSR. Traps/FPSR/errno are outside the model.
// Finite positive Fs/tempo/period and finite used fields/derived results are
// OWN guards, not a claim about commercial validation or exceptional inputs.
// No LFO/audio rendering, external producer, allocation or routing integration.
} // namespace reloaded::dsp::mod::mac
