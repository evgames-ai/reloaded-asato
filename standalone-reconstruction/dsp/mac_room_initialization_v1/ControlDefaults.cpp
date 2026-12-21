#include "ControlDefaults.hpp"
#include <cmath>

#if !defined(__aarch64__)
#error "The selected-CF default projection requires ARM64."
#endif
namespace reloaded::dsp::experimental::mac_room_initialization_v1 {
namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
namespace {
float roundAway(float x) noexcept {float y;asm volatile("frinta %s0, %s1":"=w"(y):"w"(x));return y;}
float minimumNumber(float x,float y) noexcept {float z;asm volatile("fminnm %s0, %s1, %s2":"=w"(z):"w"(x),"w"(y));return z;}
float maximumNumber(float x,float y) noexcept {float z;asm volatile("fmaxnm %s0, %s1, %s2":"=w"(z):"w"(x),"w"(y));return z;}
}
bool projectControlDefault(const ControlDefault& d,float& output) noexcept {
    const float step=d.step,candidate=d.candidate,lower=d.lower;
    if(!ar::finite(step)||!ar::finite(candidate)||!ar::finite(lower))return false;
    float value=candidate;
    if(step>0.f) {
        const float distance=ar::sub(candidate,lower);
        const float quotient=ar::div(distance,step);
        if(!ar::finite(distance)||!ar::finite(quotient))return false;
        const float integral=roundAway(quotient);
        value=std::fma(integral,step,lower);
        if(!ar::finite(integral)||!ar::finite(value))return false;
    }
    const float upper=d.upper;
    if(!ar::finite(upper))return false;
    value=minimumNumber(value,upper);
    value=maximumNumber(lower,value);
    if(!ar::finite(value))return false;
    output=value;return true;
}
bool applyControlDefaults(std::span<DefaultSlot> slots) noexcept {
    ar::AddressSpan span;
    if(!ar::addressSpan(slots.data(),slots.size_bytes(),span))return slots.empty();
    for(auto& slot:slots) {
        ar::AddressSpan descriptor;
        if(!slot.descriptor||!ar::addressSpan(slot.descriptor,sizeof(ControlDefault),descriptor)
           ||ar::overlap(span,descriptor))return false;
        if(slot.context) {
            ar::AddressSpan point;
            if(!ar::addressSpan(slot.context,1,point)||ar::overlap(span,point)
               ||ar::overlap(descriptor,point))return false;
        }
        float value;
        if(!projectControlDefault(*slot.descriptor,value))return false;
        slot.value=value;
        if(slot.apply&&!slot.apply(slot.context,value))return false;
    }
    return true;
}
} // namespace reloaded::dsp::experimental::mac_room_initialization_v1
