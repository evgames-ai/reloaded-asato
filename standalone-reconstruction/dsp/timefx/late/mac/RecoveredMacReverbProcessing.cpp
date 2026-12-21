#include "RecoveredMacReverbProcessing.hpp"
#include "RecoveredMacReverbEarlyProcessing.hpp"
#include "RecoveredMacReverbArithmetic.hpp"
#include "RecoveredMacReverbBInput.hpp"
#include "RecoveredMacReverbAMix.hpp"
#include "../RecoveredLatePreparation.hpp"
#include "../../RecoveredEarlyReflections.hpp"
#include "../../tape/RecoveredTapePrimitives.hpp"
#include "../../tape/mac/RecoveredMacTapeProcessing.hpp"
#include "../../../amps/mac/RecoveredMacStereoGain.hpp"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <initializer_list>

#if !defined(__APPLE__) || !defined(__aarch64__)
#error "Partial Mac Reverb processing requires macOS ARM64; no numerical fallback"
#endif

namespace reloaded::dsp::timefx::late::mac {
namespace {
using Block=std::array<float,32>;
using Context=ReverbProcessingContext;
namespace tapeMac=::reloaded::dsp::timefx::tape::mac;

// These are the existing OWN byte projections, never native Source pointers.
template<class T>T& at(std::uint8_t* p,std::size_t offset) noexcept {
    return *reinterpret_cast<T*>(p+offset);
}

bool fail(Context& context) noexcept {
    rejectReverbProcessing(context);return false;
}

void scale32(float* audio,float value) noexcept {
    for(unsigned i=0;i<32;++i)audio[i]=value*audio[i];
}

// Strict float addition in the observed CF operand and channel-block order.
// The finite/disjoint value scope does not claim native exception cadence.
void combine32(float* output,const float* first,const float* second) noexcept {
    for(unsigned i=0;i<32;++i)output[i]=first[i]+second[i];
}

template<class Filter>
bool filter32(float* audio,Filter& source,Context& context) noexcept {
    const auto& c=source.coefficients;
    const tapeMac::BiquadCoefficients coefficients{c[0],c[1],c[2],c[3],c[4]};
    tapeMac::BiquadHistory history{source.history[0],source.history[1]};
    if(!tapeMac::biquadBlock32({audio,32},{&coefficients,&history}))return fail(context);
    source.history[0]=history.z1;source.history[1]=history.z2;
    // Retain the independent multiplication after the checked recurrence.
    // No early scale validation or folding into another scale is introduced.
    scale32(audio,source.scale);return true;
}

template<class SourceGain>
void stereoGain32(float* left,float* right,SourceGain& source) noexcept {
    GainState gain{source.current,source.target,source.remaining};
    ::reloaded::dsp::amps::mac::processStereoGainBlock32(left,right,gain);
    source.current=gain.current;source.remaining=gain.remainingSamples;
}

bool filterPair32(float* left,float* right,std::uint8_t* state,
                  unsigned offset,unsigned outputScale,Context& context) noexcept {
    // CF16e8200..8230 and16e87f8..8828 finish L's shared scale before R.
    if(!filter32(left,at<LateFilter>(state,offset),context))return false;
    scale32(left,at<float>(state,outputScale));
    if(!filter32(right,at<LateFilter>(state,offset+60),context))return false;
    scale32(right,at<float>(state,outputScale));return true;
}

// Specialize only the last B input pair. Preserve both checked prefixes,
// left shared scaling and the fresh right-side shared-scale load position.
bool filterBInputPair32(float* left,float* right,float* mono,std::uint8_t* state,
                       Context& context) noexcept {
    if(!filter32(left,at<LateFilter>(state,0x2d178),context))return false;
    scale32(left,at<float>(state,0x2d1f0));
    if(!filter32(right,at<LateFilter>(state,0x2d178+60),context))return false;
    const float sharedScale=at<float>(state,0x2d1f0);
    arithmetic::finishBInputBlock32(mono,left,right,sharedScale);return true;
}

bool shellBand32(float* left,float* right,tape::TapeStereoBand& band,
                 Context& context) noexcept {
    // L recurrence/scale commits before visiting R; one shared gain follows.
    if(!filter32(left,band.filters[0],context))return false;
    if(!filter32(right,band.filters[1],context))return false;
    stereoGain32(left,right,band.gain);return true;
}

void delayPair(float* left,float* right,std::uint8_t* p,
               unsigned latency,unsigned write,unsigned rings) noexcept {
    auto& index=at<std::uint32_t>(p,write);
    const auto delay=at<std::uint32_t>(p,latency);
    auto* ringL=reinterpret_cast<float*>(p+rings);auto* ringR=ringL+128;
    for(unsigned i=0;i<32;++i){
        ringL[index]=left[i];const auto read=(index-delay)&127u;
        ringR[index]=right[i];left[i]=ringL[read];right[i]=ringR[read];
        index=(index+1)&127u;
    }
}

// Ordinary allpasses retain V27b arithmetic; selected A tap values and
// modulation, B taps, oscillators and feedback use their arithmetic leaves.
void allpassA(Block& audio,LateRing& ring,unsigned delay) noexcept {
    Block delayed,write;readLateRingBlock32(delayed.data(),ring,delay);
    for(unsigned i=0;i<32;++i)write[i]=-.7f*delayed[i]+audio[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)audio[i]=.7f*write[i]+delayed[i];
}

void modulatedAllpassA(Block& output,const Block& input,LateRing& ring,
                       unsigned delay,float previous,float next) noexcept {
    Block write;arithmetic::modulatedRingBlock32(output.data(),ring,delay,previous,next);
    for(unsigned i=0;i<32;++i)write[i]=-.7f*output[i]+input[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)output[i]=.7f*write[i]+output[i];
}

bool networkA32(float* left,float* right,const float* inputLeft,
                const float* inputRight,LateNetworkAState& s,Context& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    const auto oscillator=arithmetic::oscillatorStep(s.oscillatorX,s.oscillatorY,s.oscillatorIncrement);
    const auto oscillator2=arithmetic::oscillatorStep(s.oscillator2X,s.oscillator2Y,s.oscillator2Increment);
    const float x=oscillator.x,y=oscillator.y;
    const float x2=oscillator2.x,y2=oscillator2.y;
    s.oscillatorX=x;s.oscillatorY=y;s.oscillator2X=x2;s.oscillator2Y=y2;
    const float modulationScale=static_cast<float>(s.modulationScale);
    const std::array<float,4> next{modulationScale*x,modulationScale*y,
                                  modulationScale*x2,modulationScale*y2};
    constexpr unsigned tapLeft[]{0xc9,0x541,0x1e7,0x6f4};
    constexpr unsigned tapRight[]{0x4b1,0x91,0x381,0x30c};
    arithmetic::FourTapBlocks taps;
    for(unsigned j=0;j<4;++j)readLateRingBlock32(taps[j].data(),s.rings[14+j],tapLeft[j]);
    arithmetic::mixATapBlocks32(left,taps,false);
    for(unsigned j=0;j<4;++j)readLateRingBlock32(taps[j].data(),s.rings[14+j],tapRight[j]);
    arithmetic::mixATapBlocks32(right,taps,true);
    Block diffuseLeft,diffuseRight;
    readLateRingBlock32(diffuseLeft.data(),s.rings[0],s.predelaySamples);
    readLateRingBlock32(diffuseRight.data(),s.rings[1],s.predelaySamples);
    writeLateRingBlock32(s.rings[0],inputLeft);writeLateRingBlock32(s.rings[1],inputRight);
    constexpr unsigned delayLeft[]{0xe0,0x1ae,0x358,0x441};
    constexpr unsigned delayRight[]{0x9c,0x212,0x3bc,0x509};
    for(unsigned j=0;j<4;++j)allpassA(diffuseLeft,s.rings[2+j],delayLeft[j]);
    for(unsigned j=0;j<4;++j)allpassA(diffuseRight,s.rings[6+j],delayRight[j]);
    std::array<Block,4> tank;
    constexpr unsigned tankDelays[]{0xe24,0x11ef,0x1123,0xe5f};
    for(unsigned j=0;j<4;++j)readLateRingBlock32(tank[j].data(),s.rings[14+j],tankDelays[j]);
    for(unsigned j=0;j<4;++j){
        if(!filter32(tank[j].data(),s.filters[j],context))return false;
        if(!filter32(tank[j].data(),s.filters[4+j],context))return false;
    }
    for(unsigned j=0;j<4;++j){const auto& input=(j%2==0)?diffuseLeft:diffuseRight;
        arithmetic::feedbackBlock32(tank[j].data(),input.data(),s.feedback);}
    std::array<Block,4> feedback;
    constexpr unsigned modDelays[]{0x8fd,0xb56,0xc63,0x961};
    constexpr unsigned branch[]{3,0,1,2};
    for(unsigned j=0;j<4;++j)modulatedAllpassA(feedback[j],tank[branch[j]],s.rings[10+j],
        modDelays[j],s.previousModulation[j],next[j]);
    for(unsigned j=0;j<4;++j)writeLateRingBlock32(s.rings[14+j],feedback[j].data());
    s.previousModulation=next;return true;
}

void tapB(float* output,LateRing& ring,unsigned delay,bool subtract) noexcept {
    Block value;readLateRingBlock32(value.data(),ring,delay);
    arithmetic::pointSixAccumulateBlock32(output,value.data(),subtract);
}

void allpassB(Block& audio,LateRing& ring,unsigned delay,float coefficient) noexcept {
    Block delayed,write;readLateRingBlock32(delayed.data(),ring,delay);
    for(unsigned i=0;i<32;++i)write[i]=-(coefficient*delayed[i])+audio[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)audio[i]=coefficient*write[i]+delayed[i];
}

void modulatedAllpassB(Block& output,const Block& input,LateRing& ring,unsigned delay,
                       float previous,float next,float coefficient) noexcept {
    Block write;arithmetic::modulatedRingBlock32(output.data(),ring,delay,previous,next);
    for(unsigned i=0;i<32;++i)write[i]=-(coefficient*output[i])+input[i];
    writeLateRingBlock32(ring,write.data());
    for(unsigned i=0;i<32;++i)output[i]=coefficient*write[i]+output[i];
}

bool networkB32(float* left,float* right,const float* mono,
                LateNetworkBState& s,Context& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    std::fill_n(left,32,0.0f);std::fill_n(right,32,0.0f);
    const auto oscillator=arithmetic::oscillatorStep(s.oscillatorX,s.oscillatorY,s.oscillatorIncrement);
    const float x=oscillator.x,y=oscillator.y;
    s.oscillatorX=x;s.oscillatorY=y;
    const float modulationScale=static_cast<float>(s.modulationScale);
    const std::array<float,2> next{modulationScale*x,y*modulationScale};
    constexpr unsigned leftRing[]{10,10,12,9,11,7,8};
    constexpr unsigned leftDelay[]{0x1ad,0x129f,0xc93,0xc8a,0x6b7,0x12e,0xc0d};
    constexpr unsigned rightRing[]{9,9,11,10,12,7,8};
    constexpr unsigned rightDelay[]{0x239,0x16d9,0x10d7,0xd4d,0xc3,0x21c,0x7bd};
    for(unsigned j=0;j<7;++j)tapB(left,s.rings[leftRing[j]],leftDelay[j],j>=3);
    for(unsigned j=0;j<7;++j)tapB(right,s.rings[rightRing[j]],rightDelay[j],j>=3);
    Block diffuse;
    arithmetic::doubleBInputBlock32(diffuse.data(),mono);
    allpassB(diffuse,s.rings[1],0xe5,s.inputDiffusion1);
    allpassB(diffuse,s.rings[2],0xad,s.inputDiffusion1);
    allpassB(diffuse,s.rings[3],0x263,s.inputDiffusion2);
    allpassB(diffuse,s.rings[4],0x1bf,s.inputDiffusion2);
    Block branchA,branchB;
    readLateRingBlock32(branchA.data(),s.rings[11],6000);
    readLateRingBlock32(branchB.data(),s.rings[12],0x13ed);
    arithmetic::feedbackPairBlock32(branchA.data(),branchB.data(),diffuse.data(),s.feedback);
    Block modA,modB;
    modulatedAllpassB(modA,branchB,s.rings[5],0x43c,s.previousModulation[0],next[0],s.modulatedDiffusion);
    modulatedAllpassB(modB,branchA,s.rings[6],0x5b8,s.previousModulation[1],next[1],s.modulatedDiffusion);
    readLateRingBlock32(branchA.data(),s.rings[9],0x1c0e);
    readLateRingBlock32(branchB.data(),s.rings[10],0x1a91);
    writeLateRingBlock32(s.rings[9],modA.data());writeLateRingBlock32(s.rings[10],modB.data());
    if(!filter32(branchA.data(),s.filters[0],context))return false;
    if(!filter32(branchB.data(),s.filters[1],context))return false;
    if(!filter32(branchA.data(),s.filters[2],context))return false;
    if(!filter32(branchB.data(),s.filters[3],context))return false;
    for(unsigned i=0;i<32;++i){branchA[i]=s.feedback*branchA[i];branchB[i]=s.feedback*branchB[i];}
    allpassB(branchA,s.rings[7],0xb57,s.tankDiffusion);
    allpassB(branchB,s.rings[8],0x10bc,s.tankDiffusion);
    writeLateRingBlock32(s.rings[11],branchA.data());writeLateRingBlock32(s.rings[12],branchB.data());
    s.previousModulation=next;return true;
}

// Mode/reset helpers intentionally retain the legacy OWN control policy.
// They are separate from the selected processing-only Stereo adapter above.
void legacyTarget(LateSourceGain20& g,float value) noexcept {
    GainState gain{g.current,g.target,g.remaining};
    setGainTarget(gain,{g.sampleRate,g.milliseconds},value);
    g.current=gain.current;g.target=gain.target;g.remaining=gain.remainingSamples;
}

void legacySnap(LateSourceGain20& g) noexcept {g.current=g.target;g.remaining=0;}

void resetAlgorithmB(std::uint8_t* selection) noexcept {
    auto* p=selection+0x33ae0;resetLateNetworkB(at<LateNetworkBState>(p,0x140));
    for(unsigned base:{0x2d178u,0x2d238u})for(unsigned j=0;j<2;++j)
        at<LateFilter>(p,base+j*60).history.fill(0);
    legacySnap(at<LateSourceGain20>(selection,0x60d9c));
    legacySnap(at<LateSourceGain20>(selection,0x60db0));std::memset(selection+0x60dcc,0,0x400);
}

bool algorithmA32(float* left,float* right,std::uint8_t* p,Context& context) noexcept {
    Block dryL,dryR,wetL,wetR;
    std::copy_n(left,32,dryL.data());std::copy_n(right,32,dryR.data());
    delayPair(dryL.data(),dryR.data(),p,0x332d4,0x332d8,0x332dc);
    if(!networkA32(wetL.data(),wetR.data(),left,right,
                    at<LateNetworkAState>(p,0x440),context))return false;
    std::copy_n(wetL.data(),32,left);std::copy_n(wetR.data(),32,right);
    if(!filterPair32(left,right,p,0x200,0x278,context))return false;
    if(!filterPair32(left,right,p,0x140,0x1b8,context))return false;
    if(!filterPair32(left,right,p,0x80,0xf8,context))return false;
    stereoGain32(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x332ac));
    stereoGain32(left,right,at<LateSourceGain20>(p,0x332c0));
    combine32(left,left,dryL.data());combine32(right,right,dryR.data());return true;
}

bool algorithmB32(float* left,float* right,std::uint8_t* p,Context& context) noexcept {
    if(!filterPair32(left,right,p,0x2d238,0x2d2b0,context))return false;
    Block mono;
    if(!filterBInputPair32(left,right,mono.data(),p,context))return false;
    return networkB32(left,right,mono.data(),at<LateNetworkBState>(p,0x140),context);
}

bool selection32(float* left,float* right,std::uint8_t* p,Context& context) noexcept {
    Block aL,aR,bL,bR;
    std::copy_n(left,32,aL.data());std::copy_n(right,32,aR.data());bL=aL;bR=aR;
    const auto delayed=at<std::uint32_t>(p,0x6120c);
    delayPair(delayed==0?aL.data():bL.data(),delayed==0?aR.data():bR.data(),
              p,0x61208,0x61210,0x61214);
    auto& current=at<std::int32_t>(p,0x611fc);
    const auto desired=at<std::int32_t>(p,0x611f8);
    if(current==0&&!algorithmA32(aL.data(),aR.data(),p+0x240,context))return false;
    // Keep the independent second test/reload and OWN dual-mono B policy.
    if(current==1){
        bR=bL;Block dryL=bL,dryR=bL;
        delayPair(dryL.data(),dryR.data(),p,0x60dc4,0x60dc8,0x60dcc);
        if(!algorithmB32(bL.data(),bR.data(),p+0x33ae0,context))return false;
        stereoGain32(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x60d9c));
        stereoGain32(bL.data(),bR.data(),at<LateSourceGain20>(p,0x60db0));
        combine32(bL.data(),bL.data(),dryL.data());combine32(bR.data(),bR.data(),dryR.data());
    }
    auto& ga=at<LateSourceGain20>(p,0x611d0);auto& gb=at<LateSourceGain20>(p,0x611e4);
    stereoGain32(aL.data(),aR.data(),ga);stereoGain32(bL.data(),bR.data(),gb);
    // Native combine has X1=A and X2=B, so the explicit sum is B+A.
    combine32(left,bL.data(),aL.data());combine32(right,bR.data(),aR.data());
    if(current==0&&desired==1&&(std::fabs(ga.target-ga.current)<=1e-5f||ga.remaining<=0.0f)){
        current=1;at<std::uint8_t>(p,0x61200)=0;
        resetReverbAlgorithmA(p+0x240,ReverbProcessingProfile::experimentalMacPrimitives);
        legacyTarget(gb,1.0f);
    }
    if(current==1&&desired==0&&(std::fabs(gb.target-gb.current)<=1e-5f||gb.remaining<=0.0f)){
        current=0;at<std::uint8_t>(p,0x61200)=0;resetAlgorithmB(p);legacyTarget(ga,1.0f);
    }
    return true;
}
} // namespace

bool processReverbBlock32(float* left,float* right,ReverbProcessingState& state,
                          ReverbProcessingContext& context) noexcept {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    if(context.profile!=ReverbProcessingProfile::experimentalMacPrimitives)return fail(context);
    if(!validateReverbProcessing(context))return false;
    auto* p=state.bytes.data();Block originalL,originalR,dryL,dryR,earlyL,earlyR;
    std::copy_n(left,32,originalL.data());std::copy_n(right,32,originalR.data());
    stereoGain32(left,right,at<LateSourceGain20>(p,0x92408));
    std::copy_n(left,32,dryL.data());std::copy_n(right,32,dryR.data());
    auto& index=at<std::uint32_t>(p,0x9244c);const auto latency=at<std::uint32_t>(p,0x92448);
    auto* dryRingL=reinterpret_cast<float*>(p+0x92450);auto* dryRingR=dryRingL+128;
    auto* originalRingL=dryRingR+128;auto* originalRingR=originalRingL+128;
    for(unsigned i=0;i<32;++i){const auto write=index;const auto read=(write-latency)&127u;
        originalRingL[write]=originalL[i];originalRingR[write]=originalR[i];
        dryRingL[write]=dryL[i];dryRingR[write]=dryR[i];
        originalL[i]=originalRingL[read];originalR[i]=originalRingR[read];
        dryL[i]=dryRingL[read];dryR[i]=dryRingR[read];index=(index+1)&127u;
    }
    processMacReverbEarlyBlock32(left,right,at<EarlyReflectionsState>(p,0x61ea0));
    std::copy_n(left,32,earlyL.data());std::copy_n(right,32,earlyR.data());
    delayPair(earlyL.data(),earlyR.data(),p,0x61a94,0x61a98,0x61a9c);
    if(!selection32(left,right,p+0x450,context))return false;
    stereoGain32(earlyL.data(),earlyR.data(),at<LateSourceGain20>(p,0x61a6c));
    stereoGain32(left,right,at<LateSourceGain20>(p,0x61a80));
    combine32(left,left,earlyL.data());combine32(right,right,earlyR.data());
    if(!shellBand32(left,right,at<tape::TapeStereoBand>(p,0x228),context))return false;
    if(!shellBand32(left,right,at<tape::TapeStereoBand>(p,0x40),context))return false;
    stereoGain32(originalL.data(),originalR.data(),at<LateSourceGain20>(p,0x923f4));
    stereoGain32(dryL.data(),dryR.data(),at<LateSourceGain20>(p,0x92420));
    stereoGain32(left,right,at<LateSourceGain20>(p,0x92434));
    combine32(left,left,dryL.data());combine32(right,right,dryR.data());
    combine32(left,left,originalL.data());combine32(right,right,originalR.data());return true;
}
} // namespace reloaded::dsp::timefx::late::mac
