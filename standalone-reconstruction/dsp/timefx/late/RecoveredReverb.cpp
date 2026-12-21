#include "RecoveredReverb.hpp"
#include "../../RecoveredParameterTarget.hpp"
#include "../tape/RecoveredTapeControls.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::late {
namespace {
#include "RecoveredReverbProfile.inc"
using tape::TapeControlParameter;
TapeControlParameter& parameter(ReverbObject& s,unsigned offset) noexcept {return *reinterpret_cast<TapeControlParameter*>(s.bytes.data()+offset);}
bool valid(const ReverbSettings& s) noexcept {return s.mode<=1&&s.mix>=0&&s.mix<=1&&s.decaySeconds>=1&&s.decaySeconds<=60&&s.lowCutHz>=20&&s.lowCutHz<=500&&s.highCutHz>=800&&s.highCutHz<=5000&&s.predelayMilliseconds>=1&&s.predelayMilliseconds<=200;}
ReverbSettings projectControls(ReverbSettings settings,ReverbProcessingProfile profile) noexcept {
    if(profile!=ReverbProcessingProfile::experimentalMacPrimitives)return settings;
    settings.mix=nativeMacParameterTarget(settings.mix,0.f,1.f,.01f);
    settings.predelayMilliseconds=nativeMacParameterTarget(settings.predelayMilliseconds,1.f,200.f,.1f);
    settings.decaySeconds=nativeMacParameterTarget(settings.decaySeconds,1.f,60.f,.01f);
    settings.lowCutHz=nativeMacParameterTarget(settings.lowCutHz,20.f,500.f,1.f);
    settings.highCutHz=nativeMacParameterTarget(settings.highCutHz,800.f,5000.f,1.f);
    return settings;
}
void queue(ReverbObject& s,const ReverbSettings& c) noexcept {
    const std::array<float,7> values{float(c.mode),c.mix,c.decaySeconds,c.lowCutHz,c.highCutHz,c.predelayMilliseconds,c.active?0.0f:1.0f};
    for(unsigned j=0;j<7;++j){auto& p=parameter(s,j*64);if(p.target!=values[j])tape::setTapeControlTarget(p,values[j]);}
}
}
void initializeRecoveredReverbProfile(ReverbObject& s) noexcept {
    s.bytes.fill(0);for(const auto& pair:reverbProfileWords)std::memcpy(s.bytes.data()+pair[0],&pair[1],4);
    bindReverbProcessingStorage(*reinterpret_cast<ReverbProcessingState*>(s.bytes.data()+0x1c0));
}
RecoveredReverb::RecoveredReverb():object_(std::make_unique<ReverbObject>()){resetForSettings({});}
bool RecoveredReverb::prepare(float rate,const ReverbSettings& s) noexcept {
    return prepare(rate,s,ReverbProcessingProfile::windowsPe);
}
bool RecoveredReverb::prepare(float rate,const ReverbSettings& s,ReverbProcessingProfile profile) noexcept {
    if(profile==ReverbProcessingProfile::windowsPe){
        // Keep legacy invalid-rate/settings behavior and numerical reset order.
        if(rate!=48000.f||!resetNumericForSettings(s,profile))return false;
        return prepareReverbProcessing(profile,rate,processing_);
    }
    if(!prepareReverbProcessing(profile,rate,processing_))return false;
    if(!resetNumericForSettings(s,profile)){rejectReverbProcessing(processing_);return false;}
    return true;
}
bool RecoveredReverb::resetForSettings(const ReverbSettings& s) noexcept {
    if(!validateReverbProcessing(processing_))return false;
    return resetNumericForSettings(s,processing_.profile);
}
bool RecoveredReverb::resetNumericForSettings(const ReverbSettings& s,ReverbProcessingProfile profile) noexcept {
    if(!valid(s))return false;
    initializeRecoveredReverbProfile(*object_);
    queue(*object_,projectControls(s,profile));
    if(!advanceRecoveredReverbControls(*object_,profile,true))return false;
    settings_=s;
    return true;
}
bool RecoveredReverb::setSettings(const ReverbSettings& s) noexcept {if(!reverbProcessingSupported(processing_)||!valid(s))return false;queue(*object_,projectControls(s,processing_.profile));settings_=s;return true;}
void RecoveredReverb::processBlock32(float* l,float* r) noexcept {(void)processBlock32Checked(l,r);}
bool RecoveredReverb::processBlock32Checked(float* l,float* r) noexcept {
    if(!validateReverbProcessing(processing_))return false;
    const bool controlsValid=advanceRecoveredReverbControls(*object_,processing_.profile);
    if(processing_.profile==ReverbProcessingProfile::experimentalMacPrimitives&&!controlsValid){
        rejectReverbProcessing(processing_);
        return false;
    }
    return processRecoveredReverbBlock32(l,r,*reinterpret_cast<ReverbProcessingState*>(object_->bytes.data()+0x1c0),processing_);
}
void RecoveredReverb::reset() noexcept {resetForSettings(settings_);}
} // namespace reloaded::dsp::timefx::late
