#include "RecoveredModChorusLifecycle.hpp"
#include "../amps/RecoveredAmpPower.hpp"
#include "../compressor/RecoveredCrtTanh.hpp"
#include <cstring>

namespace reloaded::dsp::mod {
namespace {
float bits(std::uint32_t b) noexcept {float f;std::memcpy(&f,&b,4);return f;}
void constructorFilter(RecoveredFilterState&f,RecoveredFilterType type,
    float frequency,float q,float gain,float scale) noexcept {
    f.sampleRate=48000.f;setRecoveredFilter(f,type,frequency,q,gain,scale);
}
}
void initializeModChorusSource(ModChorusState&s,ModClockState&clock) noexcept {
    s=ModChorusState{};s.sampleRate=48000.f;s.nativeRate=s.intensity=s.frequency=1.f;
    s.oscillator.increment=1.f/48000.f;
    //62aba0 sets both0.1ms targets before6066d0 changes only the two ramp
    // configurations. The target remains4.80000019samples until processing.
    const float initialSamples=(.001f*.1f)*48000.f;
    s.baseRamp={.1f,bits(0x3fcbb7e4),bits(0x375b9c42),.5f,initialSamples,bits(0x35a0003e),1};
    s.depthRamp={2.f,bits(0x3da2f983),bits(0x398938ec),.5f,initialSamples,bits(0x35a0003e),1};
    s.thirdRamp={100.f,bits(0x3ad09b89),bits(0x3c53b1ea),.5f,0.f,bits(0x35a0003e),1};
    s.delay.capacities.fill(4096);s.delay.cursors.fill(0);
    s.delay.feedback=0.f;s.delay.history.fill(0.f);s.delay.coefficients={1.f,0.f,0.f,1.f,0.f,0.f};
    constructorFilter(s.highpass,RecoveredFilterType::highpassFirst,115.f,bits(0x3f35c28f),1.f,1.f);
    constructorFilter(s.highShelf,RecoveredFilterType::highShelfFirst,800.f,.5f,amps::pow10ForAudio(bits(0xbe70a3d7)),1.f);
    constructorFilter(s.inputLowpass,RecoveredFilterType::lowpassSecond,5900.f,bits(0x3f35c28f),1.f,1.f);
    constructorFilter(s.outputLowpass,RecoveredFilterType::lowpassSecond,5900.f,bits(0x3f35c28f),1.f,amps::pow10ForAudio(-.1f));
    s.shapeScale=1.f/((compressor::crtTanh(2.5f)*bits(0x3dccccd0))*.4f+.9f);
    s.saturationBaseline=compressor::crtTanh(bits(0x3f05a1cb));
    s.wet.positiveStep=s.dry.positiveStep=s.wet.factor=s.dry.factor=bits(0x3bda740e);
    s.wet.negativeStep=s.dry.negativeStep=bits(0xbbda740e);
    prepareModClock(clock,48000.f,1.f);
}
void prepareModChorusSource(float rate,ModChorusState&s,ModClockState&clock) noexcept {
    setModClockSampleRate(clock,rate);s.sampleRate=rate;s.frequency=clock.freeHertz;
    s.oscillator.increment=clock.increment;s.clockSamples=std::uint32_t(clock.timer.offsetFrames);
    for(auto* f:{&s.highpass,&s.highShelf,&s.inputLowpass,&s.outputLowpass}){
        f->sampleRate=rate;setRecoveredFilter(*f,f->type,f->frequency,f->q,f->linearGain,f->postScale);f->history.fill(0.f);
    }
    s.ring.fill(0.f);s.delay.history.fill(0.f);
    resetModClockPhase(clock);s.oscillator.phase=clock.phase;
}
void prepareModChorusSourceSelected(float fs,float rate,float intensity,float db,
    std::uint32_t mode,ModChorusState&s,ModClockState&clock) noexcept {
    initializeModChorusSource(s,clock);prepareModChorusSource(fs,s,clock);
    // Private callbacks606500/510/550/5a0/5b0/5e0/610/650/690.
    s.nativeRate=rate;setModClockSynced(clock,0.f,nullptr);setModClockNoteIndex(clock,13);
    s.intensity=intensity;s.algorithm=0;setModChorusMixMode(mode,s);
    setModChorusLevel(6,db-3.f,s);setModChorusLevel(7,db-5.f,s);setModChorusLevel(8,db-6.f,s);
}
}
