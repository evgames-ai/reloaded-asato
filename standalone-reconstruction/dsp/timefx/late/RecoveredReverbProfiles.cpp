#include "RecoveredReverbProcessing.hpp"
#if defined(__APPLE__) && defined(__aarch64__)
#include "mac/RecoveredMacReverbProcessing.hpp"
#endif
#include <cmath>

namespace reloaded::dsp::timefx::late {
namespace {
#if defined(__APPLE__) && defined(__aarch64__)
bool fpEnvironment() noexcept {
    std::uint64_t value;asm volatile("mrs %0, fpcr":"=r"(value)::"memory");
    return value==0||value==(std::uint64_t{1}<<24);
}
#endif
}
void rejectReverbProcessing(ReverbProcessingContext& c) noexcept {c.valid=false;c.requiresPrepare=true;}
bool prepareReverbProcessing(ReverbProcessingProfile profile,float rate,ReverbProcessingContext& c) noexcept {
    c={profile,false,true};
    if(profile==ReverbProcessingProfile::windowsPe){c={profile,true,false};return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    if(profile==ReverbProcessingProfile::experimentalMacPrimitives&&std::isfinite(rate)&&rate==48000.f&&fpEnvironment()){
        c={profile,true,false};return true;
    }
#else
    (void)rate;
#endif
    return false;
}
bool reverbProcessingSupported(const ReverbProcessingContext& c) noexcept {
    if(!c.valid||c.requiresPrepare)return false;
    if(c.profile==ReverbProcessingProfile::windowsPe)return true;
#if defined(__APPLE__) && defined(__aarch64__)
    if(c.profile==ReverbProcessingProfile::experimentalMacPrimitives)return true;
#endif
    return false;
}
bool validateReverbProcessing(ReverbProcessingContext& c) noexcept {
    if(!reverbProcessingSupported(c)){rejectReverbProcessing(c);return false;}
#if defined(__APPLE__) && defined(__aarch64__)
    if(c.profile==ReverbProcessingProfile::experimentalMacPrimitives&&!fpEnvironment()){
        rejectReverbProcessing(c);return false;
    }
#endif
    return true;
}
bool requestReverbProcessingProfile(ReverbProcessingProfile requested,ReverbProcessingContext& c) noexcept {
    if(requested!=c.profile){rejectReverbProcessing(c);return false;}
    return reverbProcessingSupported(c);
}
bool processRecoveredReverbBlock32(float* left,float* right,ReverbProcessingState& state,
                                    ReverbProcessingContext& c) noexcept {
    if(!validateReverbProcessing(c))return false;
    if(c.profile==ReverbProcessingProfile::windowsPe){processRecoveredReverbBlock32(left,right,state);return true;}
#if defined(__APPLE__) && defined(__aarch64__)
    return mac::processReverbBlock32(left,right,state,c);
#else
    (void)left;(void)right;(void)state;rejectReverbProcessing(c);return false;
#endif
}
} // namespace reloaded::dsp::timefx::late
