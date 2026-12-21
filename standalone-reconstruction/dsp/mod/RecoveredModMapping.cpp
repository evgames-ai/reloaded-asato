#include "RecoveredModMapping.hpp"
#include <cmath>
namespace reloaded::dsp::mod {
float normalizeModSpeedProperty(float input) noexcept {
    constexpr float minimum=.69f,maximum=7.19f;
    float snapped=minimum;
    if(minimum<input&&minimum<maximum)snapped=input<maximum?input:maximum;
    const float normalized=(snapped-minimum)/(maximum-minimum);
    if(normalized<0.f)return 0.f;
    return normalized<1.f?normalized:1.f;
}
float modSpeedPropertyToNativeRate(float input) noexcept {
    const float normalized=normalizeModSpeedProperty(input);
    const float snapped=std::round(normalized/.01f)*.01f;
    return snapped<0.f?0.f:snapped>1.f?1.f:snapped;
}
}
