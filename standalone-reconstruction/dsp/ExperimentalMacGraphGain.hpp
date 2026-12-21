#pragma once
#include "amps/mac/RecoveredMacGainOwner.hpp"
#include "amps/mac/RecoveredMacFloatParameterMapping.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

// OWN investigative composition only. These explicit graph values and the
// operational-zero policy do not assert a recovered native constructor/order.
namespace reloaded::dsp::experimental {
namespace mac = amps::mac;
inline float fromWord(std::uint32_t w) noexcept {float f;std::memcpy(&f,&w,4);return f;}
inline std::uint32_t word(float f) noexcept {std::uint32_t w;std::memcpy(&w,&f,4);return w;}

class MacGraphGain {
public:
    MacGraphGain() noexcept {
        std::memset(&owner,0,sizeof(owner));std::memset(&work,0,sizeof(work));
    }
    static float graphGain() noexcept {return fromWord(0x35c00000u);}
    static mac::MacFloatParameterDescriptor descriptor() noexcept {
        return {-96.f,96.f,fromWord(0x3dcccccdu),1.f};
    }
    // First Mac epoch: graph -> model event -> numerical SNAP/FORCE. Reprepare
    // retains logical state and the old linear target, never reseeds the XML.
    bool prepare(float rate,float modelDb,bool acceptsModel=true) noexcept {
        auto staged=*this;
        if(!staged.initialized) {
            mac::seedMacGainOwnerOperationalFields(staged.owner);
            if(!mac::setMacGainOwnerPhysicalTarget(staged.owner,
                    mac::MacGainPhysicalParameter::magnitudeDecibels,graphGain())
               ||!mac::setMacGainOwnerPhysicalTarget(staged.owner,
                    mac::MacGainPhysicalParameter::polarityValue,0.f))return false;
            staged.physical=staged.owner.nodes[0].target;staged.initialized=true;
        }
        if(acceptsModel&&!staged.importModel(modelDb))return false;
        if(!mac::prepareMacGainOwnerNumerical(staged.owner,rate))return false;
        *this=staged;return true;
    }
    // A snapshot is an event, not a reset or prepare. The preset dB stays in
    // the caller; only native-normalized comparison may update the physical.
    bool importModel(float modelDb) noexcept {
        if(!initialized||!std::isfinite(modelDb)||modelDb< -24.f||modelDb>24.f)return false;
        auto staged=*this;
        float n=0.f,target=staged.physical;
        if(!mac::macFloatToNativeNormalized(descriptor(),modelDb,n))return false;
        const auto decision=mac::setMacFloatParameterNormalized(descriptor(),n,target);
        if(decision==mac::MacFloatParameterUpdate::rejected)return false;
        if(decision==mac::MacFloatParameterUpdate::assigned) {
            if(!mac::setMacGainOwnerPhysicalTarget(staged.owner,
                    mac::MacGainPhysicalParameter::magnitudeDecibels,target))return false;
            staged.physical=target;
        }
        if(word(staged.physical)!=word(staged.owner.nodes[0].target))return false;
        *this=staged;return true;
    }
    bool mono(float* samples) noexcept {
        return initialized&&mac::processMacGainOwnerMonoBlock32(samples,owner,work);
    }
    bool stereo(float* left,float* right) noexcept {
        return initialized&&mac::processMacGainOwnerStereoBlock32(left,right,owner,work);
    }
    bool ready() const noexcept {return initialized;}
    float physicalTarget() const noexcept {return physical;}
    const mac::MacGainOwnerState& state() const noexcept {return owner;}
private:
    mac::MacGainOwnerState owner;
    mac::MacGainOwnerWork work;
    float physical=0.f;
    bool initialized=false;
};

class MacGraphGains {
public:
    bool prepare(float rate,float inputDb,float outputDb) noexcept {
        auto staged=*this;
        if(!staged.input.prepare(rate,inputDb)||!staged.output.prepare(rate,outputDb)
           ||!staged.dry.prepare(rate,0.f,false))return false;
        *this=staged;return true;
    }
    bool snapshot(float inputDb,float outputDb) noexcept {
        auto staged=*this;
        if(!staged.input.importModel(inputDb)||!staged.output.importModel(outputDb))return false;
        *this=staged;return true;
    }
    MacGraphGain input,output,dry;
};
} // namespace reloaded::dsp::experimental
