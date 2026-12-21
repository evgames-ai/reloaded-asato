#include "Defaults.hpp"
#include "../mac_cab_v1/Arithmetic.hpp"
#include <math.h>

namespace reloaded::dsp::experimental::mac_host_defaults_v1 {
bool defaultMap(void*,float argument,float& result,hc::HostTargetState&) noexcept {
    namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
    if(!ar::finite(argument))return false;
    const float angle=ar::mul(argument,ar::fromBits(0x3fc90fdbu));
    if(!ar::finite(angle))return false;
    const float mapped=::sinf(angle);
    if(!ar::finite(mapped))return false;
    result=mapped;
    return true;
}
bool defaultProbe(void*,std::uint32_t& result,hc::HostTargetState&) noexcept {
    result=0;
    return true;
}
hc::HostTargetProviders localDefaultProviders() noexcept {
    return {{nullptr,defaultMap},{nullptr,defaultMap},nullptr,defaultProbe};
}
} // namespace reloaded::dsp::experimental::mac_host_defaults_v1
