#pragma once
#include "ExperimentalMacInputGate.hpp"
#include "amps/mac/RecoveredMacFloatParameterMapping.hpp"

// OWN composition of selected local operations plus kind1 [0,1,.001,1]
// descriptor delivery. Global public restore/cold order remains unproved;
// see INTEGRATION_POLICY_REV2. No reference PCM was used to select this policy.
// This is not the commercial object's ABI or a call into its executable.
namespace reloaded::dsp::experimental {
class MacGraphGate {
public:
    static amps::mac::MacFloatParameterDescriptor descriptor() noexcept {
        return {0.f,1.f,macgate::fromWord(0x3a83126fu),1.f};
    }
    bool prepare(float fs,float normalized) noexcept {
        if(!std::isfinite(fs)||fs!=48000.f||!admitted(normalized))return false;
        auto staged=*this;
        if(!staged.initialized) {
            macgate::seed(staged.core);
            const auto seed=macgate::observedControlSeed();
            staged.target=seed.target;staged.current=seed.current;
            staged.increment=seed.increment;staged.mode=seed.mode;
            staged.dirty=seed.dirty;staged.remaining=seed.remaining;
            staged.initialized=true;
        }
        if(!staged.snapshot(normalized)||!macgate::prepare(staged.core,fs)
           ||!staged.force())return false;
        *this=staged;return true;
    }
    bool snapshot(float normalized) noexcept {
        if(!initialized||!admitted(normalized))return false;
        auto staged=*this;
        float physical=staged.target;
        // Direct inverse entry1669cdc, with no unproved outer equality guard.
        if(!amps::mac::macFloatFromNativeNormalized(descriptor(),normalized,physical))return false;
        // Selected callable target leaf: even an assignment quantizing to the
        // old physical value recomputes increment; steps0, dirty OR inequality.
        const float nextIncrement=physical-staged.current;
        if(!std::isfinite(nextIncrement))return false;
        staged.dirty=staged.dirty||staged.target!=physical;
        staged.target=physical;staged.increment=nextIncrement;
        *this=staged;return true;
    }
    bool tick() noexcept {
        if(!initialized)return false;
        if(!dirty)return true;
        auto staged=*this;
        if(staged.mode==0&&staged.remaining!=0) {
            const float next=staged.current+staged.increment;
            if(!admitted(next))return false;
            staged.current=next;--staged.remaining;
        } else {
            staged.current=staged.target;staged.dirty=0;staged.remaining=0;
        }
        if(!macgate::setThresholdNormalized(staged.core,staged.current))return false;
        *this=staged;return true;
    }
    bool process(float* audio,const float* detector,bool active) noexcept {
        auto staged=*this;
        if(!staged.tick())return false;
        if(active&&!macgate::process32(audio,detector,staged.core))return false;
        *this=staged;return true;
    }
    bool ready() const noexcept {return initialized;}
    const macgate::State& state() const noexcept {return core;}
    float scalarTarget() const noexcept {return target;}
    float scalarCurrent() const noexcept {return current;}
    std::uint32_t scalarDirty() const noexcept {return dirty;}
private:
    static bool admitted(float n) noexcept {return std::isfinite(n)&&n>=0.f&&n<=1.f;}
    bool force() noexcept {
        auto staged=*this;
        staged.current=staged.target;staged.dirty=0;staged.remaining=0;
        if(!macgate::setThresholdNormalized(staged.core,staged.current))return false;
        *this=staged;return true;
    }
    macgate::State core{};
    float target=0.f,current=0.f,increment=0.f;
    std::uint32_t mode=0,dirty=0,remaining=0;
    bool initialized=false;
};

class MacGraphGates {
public:
    bool prepare(float fs,float normalized) noexcept {
        auto staged=*this;
        for(auto& gate:staged.channels)if(!gate.prepare(fs,normalized))return false;
        *this=staged;return true;
    }
    bool snapshot(float normalized) noexcept {
        auto staged=*this;
        for(auto& gate:staged.channels)if(!gate.snapshot(normalized))return false;
        *this=staged;return true;
    }
    bool process(unsigned channel,float* audio,const float* detector,bool active) noexcept {
        return channel<channels.size()&&channels[channel].process(audio,detector,active);
    }
    const MacGraphGate& channel(unsigned n) const noexcept {return channels[n];}
private:
    std::array<MacGraphGate,2> channels;
};
} // namespace reloaded::dsp::experimental
