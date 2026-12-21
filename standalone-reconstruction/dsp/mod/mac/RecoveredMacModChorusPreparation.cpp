#include "RecoveredMacModChorusPreparation.hpp"
#include <cmath>
#include <cstring>
#include <limits>
#if defined(__APPLE__)
 #include <math.h> // Darwin local __exp10f, tanf and sqrtf; no pow substitution.
#endif

namespace reloaded::dsp::mod::mac {
#if defined(__APPLE__)
namespace {
static_assert(sizeof(float)==4&&std::numeric_limits<float>::is_iec559
              &&std::numeric_limits<float>::radix==2
              &&std::numeric_limits<float>::digits==24
              &&std::numeric_limits<float>::max_exponent==128);
static_assert(sizeof(double)==8&&std::numeric_limits<double>::is_iec559
              &&std::numeric_limits<double>::digits==53);

float preparationWord(std::uint32_t bits) noexcept {
    float result;std::memcpy(&result,&bits,sizeof(result));return result;
}
bool finitePreparationWord(float value) noexcept {return std::isfinite(value);}

struct FilterDescriptor {
    unsigned mode;
    std::uint32_t frequency,quality,amplitudeArgument,postScaleArgument;
};
constexpr FilterDescriptor highpassDescriptor{2u,0x42e60000u,0x3f35c28fu,0u,0u};
constexpr FilterDescriptor shelfDescriptor{7u,0x44480000u,0x3f000000u,0xbe70a3d7u,0u};
constexpr FilterDescriptor inputDescriptor{1u,0x45b86000u,0x3f35c28fu,0u,0u};
constexpr FilterDescriptor outputDescriptor{1u,0x45b86000u,0x3f35c28fu,0u,0xbdcccccdu};

bool prepareSection(MacChorusFilterState& candidate,const FilterDescriptor& descriptor,
                    float sampleRate) noexcept {
    const float amplitude=::__exp10f(preparationWord(descriptor.amplitudeArgument));
    const float postScale=::__exp10f(preparationWord(descriptor.postScaleArgument));
    if(!finitePreparationWord(amplitude)||!finitePreparationWord(postScale))return false;
    const float scaledFrequency=preparationWord(descriptor.frequency)*preparationWord(0x40490fdbu);
    const float angle=scaledFrequency/sampleRate;
    if(!finitePreparationWord(scaledFrequency)||!finitePreparationWord(angle))return false;
    const float tangent=::tanf(angle); // Exactly one float tangent per section.
    if(!finitePreparationWord(tangent))return false;
    float c0,c1,c2,c3,c4;
    if(descriptor.mode==1u) {
        // Physical mathematical arm169e2ac. c0..c4 map to b0,b1,b2,a1,a2.
        if(tangent==0.f)return false;
        const float u=1.f/tangent;
        const float u2=u*u;
        const float v=u/preparationWord(descriptor.quality);
        if(!finitePreparationWord(u)||!finitePreparationWord(u2)||!finitePreparationWord(v))return false;
        const float vPlusOne=v+1.f;
        const float denominator=std::fma(u,u,vPlusOne); // NOT u2+vPlusOne.
        if(!finitePreparationWord(vPlusOne)||!finitePreparationWord(denominator)||denominator==0.f)return false;
        const float r=1.f/denominator;
        const float twoR=r+r;
        if(!finitePreparationWord(r)||!finitePreparationWord(twoR))return false;
        c0=r;c1=twoR;c2=r;
        c3=std::fma(-u2,twoR,twoR); // FMSUB uses the rounded u2.
        const float oneMinusV=1.f-v;
        const float tail=std::fma(u,u,oneMinusV); // Fused u*u, not rounded u2.
        if(!finitePreparationWord(oneMinusV)||!finitePreparationWord(tail))return false;
        c4=r*tail;
    } else if(descriptor.mode==2u) {
        // Physical mathematical arm169e2fc, independent of the unused quality.
        const float denominator=tangent+1.f;
        if(!finitePreparationWord(denominator)||denominator==0.f)return false;
        const float r=1.f/denominator;
        if(!finitePreparationWord(r))return false;
        c0=r;c1=-r;c2=0.f;
        c3=std::fma(tangent,r,-r); // FNMSUB(a,b,c) = FMA(a,b,-c).
        c4=0.f;
    } else if(descriptor.mode==7u) {
        // Physical mathematical arm169e4f4. SQRT is the local float provider.
        const float h=::sqrtf(amplitude);
        if(!finitePreparationWord(h))return false;
        const float p=tangent*h;
        const float denominator=std::fma(tangent,h,1.f); // Does not consume p.
        if(!finitePreparationWord(p)||!finitePreparationWord(denominator)||denominator==0.f)return false;
        const float r=1.f/denominator;
        if(!finitePreparationWord(r))return false;
        const float b=std::fma(tangent,h,amplitude);
        const float c=std::fma(tangent,h,-amplitude);
        if(!finitePreparationWord(b)||!finitePreparationWord(c))return false;
        c0=r*b;c1=r*c;c2=0.f;
        c3=std::fma(p,r,-r); // This FNMSUB DOES consume rounded p.
        c4=0.f;
    } else return false; // No unqualified physical arms or generic mode map.
    if(!finitePreparationWord(c0)||!finitePreparationWord(c1)||!finitePreparationWord(c2)
       ||!finitePreparationWord(c3)||!finitePreparationWord(c4))return false;
    candidate.postScale=postScale;
    candidate.b0=c0;candidate.b1=c1;candidate.b2=c2;
    candidate.a1=c3;candidate.a2=c4;
    candidate.history[0]=0.f;candidate.history[1]=0.f;
    return true;
}

void coldRamp(ModBlockRamp& ramp,const std::uint32_t (&words)[7]) noexcept {
    ramp.configuration=preparationWord(words[0]);ramp.coefficient=preparationWord(words[1]);
    ramp.factor=preparationWord(words[2]);ramp.current=preparationWord(words[3]);
    ramp.target=preparationWord(words[4]);ramp.epsilon=preparationWord(words[5]);
    ramp.active=words[6];
}
void coldGain(ModPairGain& gain) noexcept {
    gain.current=0.f;gain.increment=0.f;gain.target=0.f;gain.previous=0.f;
    gain.positiveStep=preparationWord(0x3bda740du);
    gain.negativeStep=preparationWord(0xbbda740du);
    gain.factor=preparationWord(0x3bda740du);
}
}
#endif

bool prepareMacModChorusFilters(MacModChorusAudioState& audio,float sampleRate) noexcept {
#if defined(__APPLE__)
    if(!finitePreparationWord(sampleRate)||sampleRate<=0.f)return false;
    MacChorusFilterState highpass,shelf,input,output;
    // Preserve old section padding without numerically reading old values.
    std::memcpy(&highpass,&audio.highpass,sizeof(highpass));
    std::memcpy(&shelf,&audio.highShelf,sizeof(shelf));
    std::memcpy(&input,&audio.inputLowpass,sizeof(input));
    std::memcpy(&output,&audio.outputLowpass,sizeof(output));
    if(!prepareSection(highpass,highpassDescriptor,sampleRate)
       ||!prepareSection(shelf,shelfDescriptor,sampleRate)
       ||!prepareSection(input,inputDescriptor,sampleRate)
       ||!prepareSection(output,outputDescriptor,sampleRate))return false;
    std::memcpy(&audio.highpass,&highpass,sizeof(highpass));
    std::memcpy(&audio.highShelf,&shelf,sizeof(shelf));
    std::memcpy(&audio.inputLowpass,&input,sizeof(input));
    std::memcpy(&audio.outputLowpass,&output,sizeof(output));return true;
#else
    (void)audio;(void)sampleRate;return false;
#endif
}

bool seedMacModChorusVoiceCold(MacModChorusVoiceState& state) noexcept {
#if defined(__APPLE__)
    MacModChorusVoiceState next;
    std::memset(&next,0,sizeof(next)); // Every own byte; no inherited seed policy.
    seedMacModClockColdNumericalState(next.clock,next.timeline);
    // Final ordinary clock stage from COLD_FINAL_CLOCK_ADDENDUM, not the earlier seed.
    next.clock.freeHertz=1.f;next.clock.syncHertz=2.f;
    next.clock.increment=preparationWord(0x37aec33eu);
    next.shape.upScale=preparationWord(0x40000000u);
    next.shape.downScale=preparationWord(0x40000000u);
    next.shape.split=preparationWord(0x3f0ccccdu);
    next.shape.leftSlope=preparationWord(0x3f68ba2eu);
    next.shape.rightSlope=preparationWord(0x3f8e38e4u);
    next.shape.blend=0.f;
    auto& audio=next.audio;auto& intensity=audio.intensity;
    intensity.delaySampleRate=preparationWord(0x473b8000u);
    intensity.baseDelayMilliseconds=preparationWord(0x3dcccccdu);
    intensity.depthDelayMilliseconds=preparationWord(0x3dcccccdu);
    intensity.negativeDelay=0u;intensity.centeredDelay=0u;
    constexpr std::uint32_t ramps[3][7]={
        {0x3dcccccdu,0x3fcbb7e4u,0x375b9c42u,0x3f000000u,0x4099999bu,0x35a0003eu,1u},
        {0x40000000u,0x3da2f983u,0x398938ecu,0x3f000000u,0x4099999bu,0x35a0003eu,1u},
        {0x42c80000u,0x3ad09b89u,0x3c53b1eau,0x3f000000u,0x00000000u,0x35a0003eu,1u}};
    coldRamp(intensity.baseRamp,ramps[0]);coldRamp(intensity.depthRamp,ramps[1]);
    coldRamp(intensity.thirdRamp,ramps[2]);
    audio.delay.coefficients[0]=1.f;audio.delay.coefficients[3]=1.f;
    for(auto& capacity:audio.delay.capacities)capacity=4096u;
    // Other delay coefficients, feedback/histories/cursors/ring are explicit+0.
    coldGain(audio.wet);coldGain(audio.dry);
    audio.shapeScale=preparationWord(0x3f883f71u);
    audio.saturationBaseline=preparationWord(0x3ef55f3au);
    if(!prepareMacModChorusFilters(audio,48000.f))return false;
    std::memcpy(&state,&next,sizeof(state));return true;
#else
    (void)state;return false;
#endif
}
} // namespace reloaded::dsp::mod::mac
