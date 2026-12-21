#include "RecoveredMacModTremoloControls.hpp"
#include <cmath>

namespace reloaded::dsp::mod::mac {
bool mapMacModTremoloRate(float value,float& hertz) noexcept {
    if(!std::isfinite(value)||value<0.f||value>1.f)return false;
    static constexpr float points[]{0.f,.69f,.1f,1.04f,.5f,3.88f,.9f,6.99f,1.f,7.19f};
    for(unsigned i=1;i<5;++i)if(value<=points[2*i]) {
        const float width=points[2*i]-points[2*i-2];
        const float delta=points[2*i+1]-points[2*i-1];
        const float offset=value-points[2*i-2];
        const float product=delta*offset;
        const float quotient=product/width;
        hertz=quotient+points[2*i-1];return true;
    }
    return false;
}
bool mapMacModTremoloVoiceTarget(float value,float& target) noexcept {
    if(!std::isfinite(value))return false;
    target=std::round(value)>0.f?1.f:0.f;return true;
}
bool mapMacModTremoloVoiceStep(float milliseconds,float sampleRate,float& step) noexcept {
    if(!std::isfinite(milliseconds)||!std::isfinite(sampleRate)||sampleRate<=0.f)return false;
    const float scaled=milliseconds*0x1.0624dep-10f;
    const float product=scaled*sampleRate;
    const float denominator=std::fmax(product,1.f);
    step=1.f/denominator;return true;
}
}
