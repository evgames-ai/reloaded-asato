#pragma once
#include "RecoveredModChorus.hpp"
#include <cstring>
namespace reloaded::dsp::mod::reference {
struct RawView {
    alignas(32)std::array<std::uint8_t,0x738>object{};
    template<class T>void put(unsigned at,const T&v){std::memcpy(object.data()+at,&v,sizeof(v));}
    template<class T>T get(unsigned at){T v;std::memcpy(&v,object.data()+at,sizeof(v));return v;}
    explicit RawView(ModChorusState& s){
        put(0x250,48000.f);put(0x254,s.baseDelayMilliseconds);put(0x258,s.depthDelayMilliseconds);
        put(0x25c,s.baseRamp);put(0x278,s.depthRamp);put(0x294,s.thirdRamp);
        put(0x2c0,s.delay.feedback);put(0x2c8,s.delay.coefficients.data());put(0x2d0,s.delay.history);
        put(0x308,std::uint8_t(s.centeredDelay));put(0x309,std::uint8_t(s.negativeDelay));
        put(0x320,s.ring.data());put(0x340,s.delay.capacities);put(0x350,s.delay.cursors);
        put(0x3b0,s.oscillator.reportedPhase);put(0x3b8,s.oscillator.blend);
        put(0x3c0,s.sampleRate);put(0x3e0,120.0);put(0x410,s.clockSamples);
        put(0x3f0,std::uint32_t(1));put(0x3f4,std::uint32_t(1)); // Owned free-clock rational1/1.
        put(0x510,s.frequency);put(0x520,std::uint64_t(24000));
        put(0x528,s.oscillator.phase);put(0x52c,s.oscillator.increment);put(0x538,s.oscillator.shape);
        put(0x550,s.highpass);put(0x58c,s.highShelf);put(0x5c8,s.inputLowpass);put(0x604,s.outputLowpass);
        put(0x640,s.wet);put(0x65c,s.dry);put(0x678,s.shapeScale);put(0x67c,s.saturationBaseline);
        put(0x680,s.mixMode);put(0x684,s.algorithm);put(0x688,s.nativeRate);put(0x68c,s.intensity);
        put(0x690,s.vibratoLevel);put(0x694,s.chorusWetLevel);put(0x698,s.chorusDryLevel);
        const auto bits=[](std::uint32_t b){float f;std::memcpy(&f,&b,4);return f;};
        const std::array<float,10> rates{{0,.69f,.1f,1.04f,.5f,3.88f,.9f,6.99f,1.f,7.19f}};
        const std::array<float,6> depths{{0,.0625f,.5f,1.375f,1.f,bits(0x402ea7f0)}};
        const std::array<float,6> bases{{0,bits(0x40c28f5c),.5f,5.5f,1.f,bits(0x409a8f5c)}};
        const std::array<float,6> depthsOther{{0,bits(0x3da9fbe7),.5f,bits(0x40140831),1.f,bits(0x4096b852)}};
        const std::array<float,6> basesOther{{0,bits(0x4124f5c3),.5f,bits(0x4114f5c3),1.f,bits(0x410147ae)}};
        put(0x6a8,rates);put(0x6d0,depths);put(0x6e8,bases);put(0x700,depthsOther);put(0x718,basesOther);
    }
    void read(ModChorusState&s){
        s.baseDelayMilliseconds=get<float>(0x254);s.depthDelayMilliseconds=get<float>(0x258);
        s.baseRamp=get<ModBlockRamp>(0x25c);s.depthRamp=get<ModBlockRamp>(0x278);s.thirdRamp=get<ModBlockRamp>(0x294);
        s.delay.history=get<std::array<float,8>>(0x2d0);s.delay.cursors=get<std::array<std::uint32_t,4>>(0x350);
        s.clockSamples=get<std::uint32_t>(0x410);s.frequency=get<float>(0x510);
        s.oscillator.phase=get<float>(0x528);s.oscillator.increment=get<float>(0x52c);s.oscillator.reportedPhase=get<float>(0x3b0);
        s.highpass=get<RecoveredFilterState>(0x550);s.highShelf=get<RecoveredFilterState>(0x58c);
        s.inputLowpass=get<RecoveredFilterState>(0x5c8);s.outputLowpass=get<RecoveredFilterState>(0x604);
        s.wet=get<ModPairGain>(0x640);s.dry=get<ModPairGain>(0x65c);
        s.mixMode=get<std::uint32_t>(0x680);s.algorithm=get<std::uint32_t>(0x684);
        s.nativeRate=get<float>(0x688);s.intensity=get<float>(0x68c);
        s.vibratoLevel=get<float>(0x690);s.chorusWetLevel=get<float>(0x694);s.chorusDryLevel=get<float>(0x698);
    }
};
}
