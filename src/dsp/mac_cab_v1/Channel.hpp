#pragma once
#include "Convolution.hpp"
#include "PhysicalGain.hpp"
#include <array>
#include <cstdint>

namespace reloaded::dsp::experimental::mac_cab_v1 {
inline constexpr unsigned channelBanks=3,channelRingSize=128;
using ChannelBlock=std::array<float,blockSize>;

struct ChannelStereoBlock {ChannelBlock left,right;};
struct ChannelDelayPair {
    std::array<float,channelRingSize> left,right;
    std::uint32_t head,lag;
};
struct ChannelBankState {
    PhysicalGain preRight,sharedLevelPhase,merge,panLeft,panRight;
    ChannelBlock roomSend;
    // The selected pan helper writes this pair only on its mono branch.
    std::array<float,2> cachedPanGains;
};
struct ChannelState {
    std::array<ChannelBankState,channelBanks> banks;
    std::array<ChannelDelayPair,channelBanks> delays;
    std::array<PhysicalGain,channelBanks> selection;
    std::uint32_t current,requested;
    std::uint8_t transitionFlag;
};

// IR ownership/prework is external. Root composes these views from IRState.fir,
// IRState.loaderGain and IRState.coefficientsReady after its explicit prework.
// The two selectors are signed physical buffer indices, not public mic names.
struct ChannelIRView {
    ConvolutionState* fir;
    PhysicalGain* loader;
    std::int32_t selector;
    bool ready;
};
using ChannelIRViews=std::array<std::array<ChannelIRView,2>,channelBanks>;

struct ChannelWork {
    std::array<ChannelStereoBlock,channelBanks> bank;
    ChannelBlock convolutionOutput,mergeEnvelope;
    ChannelStereoBlock mixedOutput;
};

// OWN semantic storage only. Caller initializes every field from an explicit
// admitted descriptor. Aggregate/value initialization is not native cold seed,
// prepare, IR readiness, public projection or a complete CAB/Room policy.
// Normal domain: initialized accessible storage, finite used values/results,
// qualified RN FP environment, no concurrent mutation or arbitrary callbacks.
// State, Work, input/output stereo spans and active FIR/loader objects must be
// disjoint. Views/tables/selectors/current remain stable during this call.
// Input/output is exactly32 floats per channel, in place. Equal IR selectors
// 0/1 are supported SEQUENTIALLY; they do not denote independent L/R FIR paths.
// An invalid current follows the captured skip-cases/common-mix route; an
// invalid/equal requested value leaves selection unchanged. Active selectors
// outside0/1 or unavailable IR are unsupported, never clamped/substituted.
// False leaves caller audio unchanged, but State/Work/IR may already advance;
// the composing graph must latch the failure. No whole-state rollback claim.
bool processChannel32(float* left,float* right,ChannelState&,
                      const ChannelIRViews&,ChannelWork&) noexcept;

// Preamble alone: all3 ring pairs advance before any case selection. Structural
// and finite validation occurs before mutation. False changes no State/Work.
// Success touches only delay histories/heads and Work.bank, not IR or gains.
bool advanceChannelRings32(const float* left,const float* right,
                           ChannelState&,ChannelWork&) noexcept;

// Small closed arithmetic helpers. Exactly32 accessible, disjoint float spans
// (the ChannelWork composition guarantees this); no general partial-overlap API.
void mergeChannel32(float* right,const float* left,const float* envelope) noexcept;
void captureChannelSend32(float* send,const float* left,const float* right) noexcept;
void sumChannelBanks32(ChannelWork&) noexcept;

// Called AFTER common selection gains and output mixing. Consumes the existing
// old-bank envelope; it does not invent the upstream request/fade-out delivery.
// Invalid/equal indices are the captured no-switch route. May partially update
// current/flag before a later unsupported duration, matching the stated OWN
// failure policy rather than promising atomic transition rollback.
bool completeChannelSelection(ChannelState&) noexcept;

// Optional transcription of17780d0..17784dc for explicit cached physical pan
// and nonzero-stereo flag. No public projection, cold seed or forced current
// snap. Calls scheduleTarget in captured order, and may partially schedule
// earlier targets before an unsupported later value. Level/phase/exp10f and
// prepare/control delivery are outside this helper.
bool scheduleChannelPanTargets(ChannelBankState&,float cachedPan,bool stereo) noexcept;
} // namespace reloaded::dsp::experimental::mac_cab_v1
