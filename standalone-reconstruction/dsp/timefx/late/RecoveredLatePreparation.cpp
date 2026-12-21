#include "RecoveredLatePreparation.hpp"
#include "../../RecoveredFilterCoefficients.hpp"
#include "../../RecoveredFilterMath.hpp"
#include "../../RecoveredGain.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>

namespace reloaded::dsp::timefx::late {
namespace {
constexpr std::array<unsigned,18> offsetsA{0x348,0x9948,0x12f4c,0x132cc,0x13984,0x146e4,0x157e8,0x15a58,0x162a0,0x17190,0x185b4,0x1aa28,0x1d800,0x20a0c,0x23010,0x268a0,0x2b05c,0x2f4e8};
constexpr std::array<unsigned,18> sizesA{0x2580,0x2580,0xe0,0x1ae,0x358,0x441,0x9c,0x212,0x3bc,0x509,0x91d,0xb76,0xc83,0x981,0xe24,0x11ef,0x1123,0xe5f};
constexpr std::array<unsigned,13> offsetsB{0x244,0x9848,0x9bdc,0x9e90,0xa81c,0xaf18,0xc070,0xd7b8,0x10514,0x14804,0x1b83c,0x22280,0x28040};
constexpr std::array<unsigned,13> sizesB{0x2581,0xe5,0xad,0x263,0x1bf,0x456,0x5d2,0xb57,0x10bc,0x1c0e,0x1a91,6000,0x13ed};
float f32(std::uint32_t bits) noexcept {float v;std::memcpy(&v,&bits,4);return v;}
void design(LateFilter& f,RecoveredFilterType type,float frequency,float q,float gain) noexcept {
    f.frequency=frequency;f.q=q;f.gain=gain;f.type=static_cast<std::uint32_t>(type);f.scale=1;
    const auto c=makeRecoveredFilterCoefficients(type,frequency,q,gain,f.sampleRate);
    std::memcpy(f.coefficients.data(),&c,sizeof(c));
}
}
LateNetworkAState& lateNetworkAState(LateNetworkAStorage& s) noexcept {return *reinterpret_cast<LateNetworkAState*>(s.bytes.data());}
LateNetworkBState& lateNetworkBState(LateNetworkBStorage& s) noexcept {return *reinterpret_cast<LateNetworkBState*>(s.bytes.data());}
void bindLateNetworkAStorage(LateNetworkAStorage& storage) noexcept {
    auto& s=lateNetworkAState(storage);for(unsigned j=0;j<18;++j)s.rings[j].samples=reinterpret_cast<float*>(storage.bytes.data()+offsetsA[j]);
}
void bindLateNetworkBStorage(LateNetworkBStorage& storage) noexcept {
    auto& s=lateNetworkBState(storage);for(unsigned j=0;j<13;++j)s.rings[j].samples=reinterpret_cast<float*>(storage.bytes.data()+offsetsB[j]);
}
void resetLateNetworkAHistory(LateNetworkAState& s) noexcept {
    const float increment=crtFilterSin(f32(0x3adb9cfe))*2.0f;
    s.oscillatorX=1;s.oscillatorY=0;s.oscillatorIncrement=increment;
    s.oscillator2X=-1;s.oscillator2Y=0;s.oscillator2Increment=increment;
    s.previousModulation={static_cast<float>(s.modulationScale),0,-static_cast<float>(s.modulationScale),0};
    for(auto& ring:s.rings){ring.writeIndex=0;std::fill_n(ring.samples,ring.size,0.0f);}
    for(auto& filter:s.filters)filter.history.fill(0);
}
void resetLateNetworkA(LateNetworkAState& s) noexcept {
    resetLateNetworkAHistory(s);
    for(unsigned j=0;j<4;++j){auto& a=s.filters[j];auto& b=s.filters[4+j];a.sampleRate=b.sampleRate=48000;
        design(a,RecoveredFilterType::highShelfSecond,s.highFrequency,f32(0x3f350481),s.highGain);
        design(b,RecoveredFilterType::lowShelfSecond,s.lowFrequency,f32(0x3f350481),s.lowGain);}
}
void resetLateNetworkB(LateNetworkBState& s) noexcept {
    for(auto& ring:s.rings){ring.writeIndex=0;std::fill_n(ring.samples,ring.size,0.0f);}
    s.activePredelay=0;s.pendingPredelay=0;
    s.predelaySamples.fill(static_cast<std::uint32_t>(std::round(s.predelaySeconds*48000.0f)));
    for(unsigned j=0;j<2;++j){auto& gain=s.predelayGains[j];gain.sampleRate=48000;GainState g{gain.current,gain.target,gain.remaining};setGainTarget(g,{gain.sampleRate,gain.milliseconds},j==0?1.0f:0.0f);gain.target=g.target;gain.current=g.target;gain.remaining=0;}
    s.opaque224[1]=s.opaque224[2]=0;
    for(auto& f:s.filters)f.history.fill(0);
}
void initializeLateNetworkA(LateNetworkAStorage& storage) noexcept {
    storage.bytes.fill(0);auto& s=lateNetworkAState(storage);bindLateNetworkAStorage(storage);
    for(unsigned j=0;j<18;++j)s.rings[j].size=sizesA[j];
    s.opaque318=0x3d75c28f;s.predelaySamples=0xb3f;s.feedback=.5f;s.highGain=.8f;s.lowGain=.8f;s.highFrequency=80;s.lowFrequency=8000;s.modulationScale=32;
    resetLateNetworkA(s);
}
void initializeLateNetworkB(LateNetworkBStorage& storage) noexcept {
    storage.bytes.fill(0);auto& s=lateNetworkBState(storage);bindLateNetworkBStorage(storage);
    for(unsigned j=0;j<13;++j)s.rings[j].size=sizesB[j];
    s.modulationScale=26;s.predelaySeconds=f32(0x3d75c28f);s.predelaySamples={0xb40,0xb40};
    s.predelayGains[0]={48000,100,0,0,0};s.predelayGains[1]={48000,100,0,0,0};
    s.oscillatorX=1;s.oscillatorY=0;s.oscillatorIncrement=crtFilterSin(f32(0x3adb9cfe))*2;
    s.inputDiffusion1=.75f;s.inputDiffusion2=.625f;s.feedback=.75f;s.modulatedDiffusion=-.7f;s.tankDiffusion=.5f;
    s.opaque224={0x3c23d70a,0,0,0x432a0000,0x3f800000,0x45160000};s.previousModulation={26,0};
    for(auto& f:s.filters){f.sampleRate=48000;design(f,RecoveredFilterType::lowpassFirst,1000,.5f,1);}
    resetLateNetworkB(s);
    for(unsigned j=0;j<4;++j){auto& f=s.filters[j];design(f,j<2?RecoveredFilterType::lowShelfSecond:RecoveredFilterType::lowpassFirst,j<2?170:2400,.7f,j<2?1:0);}
}
} // namespace reloaded::dsp::timefx::late
