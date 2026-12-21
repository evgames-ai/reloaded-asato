#include "RecoveredLateNetworkA.hpp"
#include <algorithm>

namespace reloaded::dsp::timefx::late {
namespace {
using Block=std::array<float,32>;
void addTap(float* output,LateRing& ring,unsigned delay,float gain) noexcept {
    Block tap;readLateRingBlock32(tap.data(),ring,delay);
    for(unsigned i=0;i<32;++i)output[i]=gain*tap[i]+output[i];
}
void allpass(Block& audio,LateRing& ring,unsigned delay) noexcept {
    Block delayed,write;readLateRingBlock32(delayed.data(),ring,delay);
    for(unsigned i=0;i<32;++i)write[i]=-.7f*delayed[i]+audio[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)audio[i]=.7f*write[i]+delayed[i];
}
void modulatedAllpass(Block& output,const Block& input,LateRing& ring,
    unsigned delay,float previous,float next) noexcept {
    Block write;readModulatedLateRingBlock32(output.data(),ring,delay,previous,next);
    for(unsigned i=0;i<32;++i)write[i]=-.7f*output[i]+input[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)output[i]=.7f*write[i]+output[i];
}
void filter(Block& audio,LateFilter& state) noexcept {
    processLateFilterBlock32(audio.data(),state);
    for(auto& value:audio)value=state.scale*value;
}
}
void processLateNetworkABlock32(float* left,float* right,const float* inputLeft,
    const float* inputRight,LateNetworkAState& s) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    const float x=s.oscillatorX-s.oscillatorIncrement*s.oscillatorY;
    const float y=x*s.oscillatorIncrement+s.oscillatorY;
    const float x2=s.oscillator2X-s.oscillator2Increment*s.oscillator2Y;
    const float y2=x2*s.oscillator2Increment+s.oscillator2Y;
    s.oscillatorX=x;s.oscillatorY=y;s.oscillator2X=x2;s.oscillator2Y=y2;
    const float scale=static_cast<float>(s.modulationScale);
    const std::array<float,4> next{scale*x,scale*y,scale*x2,scale*y2};
    constexpr unsigned tapLeft[]{0xc9,0x541,0x1e7,0x6f4};
    constexpr unsigned tapRight[]{0x4b1,0x91,0x381,0x30c};
    constexpr float gains[]{.8f,.7f,.6f,.5f};
    for(unsigned j=0;j<4;++j)addTap(left,s.rings[14+j],tapLeft[j],gains[j]);
    for(unsigned j=0;j<4;++j)addTap(right,s.rings[14+j],tapRight[j],gains[j]);
    Block diffuseLeft,diffuseRight;
    readLateRingBlock32(diffuseLeft.data(),s.rings[0],s.predelaySamples);
    readLateRingBlock32(diffuseRight.data(),s.rings[1],s.predelaySamples);
    writeLateRingBlock32(s.rings[0],inputLeft);writeLateRingBlock32(s.rings[1],inputRight);
    constexpr unsigned delayLeft[]{0xe0,0x1ae,0x358,0x441};
    constexpr unsigned delayRight[]{0x9c,0x212,0x3bc,0x509};
    for(unsigned j=0;j<4;++j)allpass(diffuseLeft,s.rings[2+j],delayLeft[j]);
    for(unsigned j=0;j<4;++j)allpass(diffuseRight,s.rings[6+j],delayRight[j]);
    std::array<Block,4> tank;
    constexpr unsigned tankDelays[]{0xe24,0x11ef,0x1123,0xe5f};
    for(unsigned j=0;j<4;++j)readLateRingBlock32(tank[j].data(),s.rings[14+j],tankDelays[j]);
    for(unsigned j=0;j<4;++j){filter(tank[j],s.filters[j]);filter(tank[j],s.filters[4+j]);}
    for(unsigned j=0;j<4;++j){const auto& input=(j%2==0)?diffuseLeft:diffuseRight;
        for(unsigned i=0;i<32;++i)tank[j][i]=s.feedback*tank[j][i]+input[i];}
    std::array<Block,4> feedback;
    constexpr unsigned modDelays[]{0x8fd,0xb56,0xc63,0x961};
    // Source order rotates the four filtered long-delay branches by one.
    constexpr unsigned branch[]{3,0,1,2};
    for(unsigned j=0;j<4;++j)modulatedAllpass(feedback[j],tank[branch[j]],s.rings[10+j],
        modDelays[j],s.previousModulation[j],next[j]);
    for(unsigned j=0;j<4;++j)writeLateRingBlock32(s.rings[14+j],feedback[j].data());
    s.previousModulation=next;
}
} // namespace reloaded::dsp::timefx::late
