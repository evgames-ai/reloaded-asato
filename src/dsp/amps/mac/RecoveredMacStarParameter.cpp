#include "RecoveredMacStarParameter.hpp"
#include <cmath>

namespace reloaded::dsp::amps::mac {
namespace {
bool finiteOperational(const StarParameter64& node) noexcept {
    return std::isfinite(node.target)&&std::isfinite(node.current)
           &&std::isfinite(node.increment);
}
}

bool setStarParameter64Target(StarParameter64& node,float target) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!std::isfinite(target)||!finiteOperational(node))return false;
    const float difference=target-node.current;
    const float denominator=static_cast<float>(node.steps?node.steps:1u);
    const float increment=difference/denominator;
    if(!std::isfinite(increment))return false; // Own finite-state extension.
    const auto dirty=static_cast<std::uint8_t>(node.dirty|std::uint8_t(node.target!=target));
    if(dirty!=0&&node.steps!=0&&node.mode==0)node.remaining=node.steps;
    node.dirty=dirty;
    node.target=target;
    node.increment=increment;
    return true;
}

bool advanceStarParameter64(StarParameter64& node,float& emitted,bool callbackPresent) noexcept {
#if defined(__clang__)
#pragma clang fp reassociate(off) contract(off)
#endif
    if(!callbackPresent||node.dirty==0)return false;
    if(!finiteOperational(node))return false;
    if(node.mode==0&&node.remaining!=0) {
        const float current=node.current+node.increment;
        if(!std::isfinite(current))return false; // No partial counter mutation.
        node.current=current;
        --node.remaining;
    } else {
        node.current=node.target;
        node.dirty=0;
        node.remaining=0;
    }
    emitted=node.current;
    return true;
}

bool forceStarParameter64(StarParameter64& node,float& emitted,bool callbackPresent) noexcept {
    if(!callbackPresent)return false;
    if(!finiteOperational(node))return false;
    node.current=node.target;
    node.dirty=0;
    node.remaining=0;
    emitted=node.current;
    return true;
}
} // namespace reloaded::dsp::amps::mac
