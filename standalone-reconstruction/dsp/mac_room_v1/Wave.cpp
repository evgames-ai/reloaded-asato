#include "Wave.hpp"
#include "Primitives.hpp"
#include <math.h>

namespace reloaded::dsp::experimental::mac_room_v1 {
bool systemSine(void*,float phase,float& result) noexcept {
    namespace ar=::reloaded::dsp::experimental::mac_cab_v1;
    if(!ar::finite(phase))return false;
    const float value=::sinf(phase);
    if(!ar::finite(value))return false;
    result=value;return true;
}
} // namespace reloaded::dsp::experimental::mac_room_v1
