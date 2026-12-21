#pragma once
#include "RecoveredDoublerPrimitives.hpp"
#include <memory>

namespace reloaded::dsp::doubler {
struct DoublerSourceGain {
    float sampleRate,milliseconds,current,target,remaining;
};
static_assert(sizeof(DoublerSourceGain)==20);
struct DoublerCoreState {
    DoublerAdaptiveDelay* adaptive;
    float envelopeTarget;
    DoublerRandomRange envelopeRandom;
    float envelopeSampleRate,opaque124;
    std::int32_t attackBlocks;
    float opaque12c;
    std::int32_t releaseBlocks;
    float attackReciprocal,releaseReciprocal,upStep,downStep;
    std::int32_t envelopeCountdown;
    float envelopeCurrent,envelopeDepth,sampleRate;
    std::int32_t triggerCountdown,triggerAdvance;
    float spreadFirst,spreadSecond;
    std::uint32_t opaque164;
    DoublerDetectorState detector;
    DoublerRandomRange delayRandom;
    std::uint32_t opaque3b4;
    float* ring;
    std::int8_t* crossings;
    std::int32_t* periods;
    float sampleRateCopy,rightGainValue,leftGainValue,delayBase,delayScale;
    std::array<float,10> spreadFirstCurve;
    std::array<float,8> spreadSecondCurve;
    DoublerSourceGain leftGain,rightGain;
    std::uint32_t opaque454;
};
static_assert(offsetof(DoublerCoreState,detector)==0x168);
static_assert(offsetof(DoublerCoreState,delayRandom)==0x2a0);
static_assert(offsetof(DoublerCoreState,ring)==0x3b8);
static_assert(offsetof(DoublerCoreState,leftGain)==0x42c);
static_assert(offsetof(DoublerCoreState,rightGain)==0x440);
static_assert(sizeof(DoublerCoreState)==0x458);
struct DoublerControlParameter {
    std::uint32_t type;
    float defaultValue,minimum,maximum,skew;
    std::uint32_t opaque14;
    std::uint64_t callback,owner;
    float target;
    std::uint32_t flags,blocks,remaining;
    float step,current;
};
static_assert(sizeof(DoublerControlParameter)==64);
struct DoublerSourceState {
    std::array<DoublerControlParameter,4> parameters;
    DoublerSourceGain wetGain,dryGain;
    DoublerCoreState core;
    std::uint8_t enabled;
    std::array<std::uint8_t,7> opaque581;
};
static_assert(offsetof(DoublerSourceState,core)==0x128);
static_assert(offsetof(DoublerSourceState,enabled)==0x580);
static_assert(sizeof(DoublerSourceState)==0x588);
struct DoublerStorage {
    DoublerAdaptiveDelay adaptive;
    std::array<float,3200> ring;
    std::array<std::int8_t,100> crossings;
    std::array<std::int32_t,100> periods;
};
// Recovered numeric constructors and the numeric-only prepare slice. No host
// graph, allocations, vtables or source callbacks are executed by these APIs.
void initialiseDoublerSource(DoublerSourceState&,DoublerStorage&) noexcept;
void prepareDoublerSource(DoublerSourceState&,float sampleRate) noexcept;
void applyDoublerSourceCallback(DoublerSourceState&,unsigned index,float value) noexcept;
void setDoublerControlTarget(DoublerControlParameter&,float value) noexcept;
bool advanceDoublerControl(DoublerControlParameter&) noexcept;
void processDoublerCoreBlock32(float* mono,float* sidechainThenDelayed,DoublerCoreState&,DoublerArithmeticProfile = DoublerArithmeticProfile::windowsPe) noexcept;
void processDoublerSourceBlock32(float* monoThenLeft,float* sidechainThenRight,DoublerSourceState&,DoublerArithmeticProfile = DoublerArithmeticProfile::windowsPe) noexcept;

struct DoublerSettings {
    // Source node's internal `enable`, distinct from the graph mute driven by
    // public doublerActive. Graph routing/muting belongs to the caller.
    bool enabled=true;
    float spreadMilliseconds=6.0f;
    float dryDecibels=0.0f;
    float fxDecibels=1.3f;
    DoublerArithmeticProfile profile=DoublerArithmeticProfile::windowsPe;
};
class RecoveredDoubler {
public:
    RecoveredDoubler();
    ~RecoveredDoubler();
    RecoveredDoubler(const RecoveredDoubler&)=delete;
    RecoveredDoubler& operator=(const RecoveredDoubler&)=delete;
    // First qualified profile is exactly48kHz, spread3..20ms. Every method
    // after construction performs no allocation; repeated settings are inert.
    bool prepare(float sampleRate,const DoublerSettings& = {}) noexcept;
    bool resetForSettings(const DoublerSettings&) noexcept;
    // Explicit Mac boundary recovery: discard all numerical history and
    // recreate a fresh constructor+prepare profile in existing storage.
    // This is intentionally separate from the source-preserving reset.
    bool reinitializeForSettings(const DoublerSettings&) noexcept;
    bool setSettings(const DoublerSettings&) noexcept;
    void reset() noexcept;
    // Separate entry for a graph wrapper that suppresses processor calls once
    // muted. Parameter events may still be consumed at its block boundary.
    void advanceControls() noexcept;
    // Reads32 mono samples from left and32 detector samples from sidechain.
    // Existing right contents are not a stereo dry signal. right may equal
    // sidechain; left/right must be disjoint. Output reproduces140600130.
    void processBlock32(float* left,float* right,const float* sidechain) noexcept;
    const DoublerSourceState& state()const noexcept;
    const DoublerSettings& settings()const noexcept{return selected;}
private:
    struct Owned;
    std::unique_ptr<Owned> owned;
    DoublerSettings selected;
    bool ready=false;
};
} // namespace reloaded::dsp::doubler
