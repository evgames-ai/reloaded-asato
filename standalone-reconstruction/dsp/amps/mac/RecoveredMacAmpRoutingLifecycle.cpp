#include "RecoveredMacAmpRoutingLifecycle.hpp"
#include <cmath>
#include <cstdint>
#include <cstring>

namespace reloaded::dsp::amps::mac {
namespace {
constexpr float epsilon=0x1.4f8b58p-17f; //3727c5ac
std::uint32_t bits(const float& f) noexcept {
    std::uint32_t v;std::memcpy(&v,&f,sizeof(v));return v;
}
float fromBits(std::uint32_t v) noexcept {
    float f;std::memcpy(&f,&v,sizeof(f));return f;
}
void storeBits(float& f,std::uint32_t v) noexcept {
    std::memcpy(&f,&v,sizeof(v));
}
bool finiteBits(std::uint32_t v) noexcept {
    return (v&0x7f800000u)!=0x7f800000u;
}
}

void seedMacAmpRoutingOperationalFields(MacAmpRoutingState& s) noexcept {
    for(unsigned i=0;i<3;++i) {
        storeBits(s.fadeTiming[i].sampleRate,0x473b8000u);
        storeBits(s.fadeTiming[i].smoothingMilliseconds,0x42480000u);
        storeBits(s.modelFade[i].current,0u);
        storeBits(s.modelFade[i].target,0u);
        storeBits(s.modelFade[i].remainingSamples,0u);
        s.alignment[i].delaySamples=0;
        s.alignment[i].writeIndex=0;
    }
    s.requestedModel=0;s.currentModel=0;s.pending=0;
}

bool snapMacAmpRoutingForPrepare(MacAmpRoutingState& s,
                                 float sampleRate) noexcept {
    const auto rateBits=bits(sampleRate);
    if(!finiteBits(rateBits)||(rateBits&0x80000000u)||(rateBits&0x7fffffffu)==0)
        return false;
    const auto requested=s.requestedModel;
    if(requested>=3)return false;
    std::uint32_t old[3],selected[3];
    for(unsigned i=0;i<3;++i) {
        old[i]=bits(s.modelFade[i].target);
        if(!finiteBits(old[i]))return false;
    }
    for(unsigned i=0;i<3;++i) {
        const auto desiredBits=i==requested?0x3f800000u:0u;
        const float difference=std::fabs(fromBits(old[i])-fromBits(desiredBits));
        selected[i]=difference<=epsilon?old[i]:desiredBits;
    }
    s.currentModel=requested;
    for(unsigned i=0;i<3;++i) {
        storeBits(s.fadeTiming[i].sampleRate,rateBits);
        if(selected[i]!=old[i])storeBits(s.modelFade[i].target,selected[i]);
        storeBits(s.modelFade[i].current,selected[i]);
        storeBits(s.modelFade[i].remainingSamples,0u);
    }
    for(auto& ring:s.alignment)ring.samples.fill(0.f);
    return true;
}

} // namespace reloaded::dsp::amps::mac
