#pragma once
#include "ModChorusRawView.hpp"
#include "RecoveredModMono.hpp"
#include <cmath>
namespace reloaded::dsp::mod::reference {
struct MonoRawView {
    static constexpr unsigned outer=0x1c0,model=0x200,voice=model+0x3e8,chorus=model+0x1678;
    alignas(32)std::array<std::uint8_t,0x2480>object{};
    template<class T>void put(unsigned at,const T&v){std::memcpy(object.data()+at,&v,sizeof(v));}
    template<class T>T get(unsigned at){T v;std::memcpy(&v,object.data()+at,sizeof(v));return v;}
    void putGain(unsigned at,const GainState&s,const GainTiming&t){put(at,t);put(at+8,s);}
    void putRing(unsigned at,const RingDelay128State&s){put(at,s.delaySamples);put(at+4,s.writeIndex);put(at+8,s.samples);}
    void getRing(unsigned at,RingDelay128State&s){s.delaySamples=get<std::uint32_t>(at);s.writeIndex=get<std::uint32_t>(at+4);s.samples=get<std::array<float,128>>(at+8);}
    explicit MonoRawView(ModMonoState&s){
        const auto&v=s.tremolo.voice;
        put(voice,v.output);put(voice+4,v.level);put(voice+8,v.baseline);
        put(voice+0x14,v.wave.phase);put(voice+0x18,v.wave.previousPhase);put(voice+0x1c,v.wave.phaseOffset);
        put(voice+0x24,v.wave.invert);put(voice+0x30,v.wave.split);put(voice+0x38,v.wave.warp);put(voice+0x4c,v.wave.wrap);
        put(voice+0x8c,v.slew);put(voice+0xd4,v.reportedPhase);put(voice+0xd8,v.phaseOffset);put(voice+0xdc,v.shiftedPhase);
        put(voice+0xd0,s.tremolo.frequency);put(voice+0x124c,s.tremolo.intensity);
        put(voice+0xe8,v.levelTarget);put(voice+0xec,v.levelRise);put(voice+0xf0,v.levelFall);
        put(voice+0x2f0,v.phase);put(voice+0x2f4,v.increment);put(voice+0x1224,.5f);
        for(unsigned offset:{0x188u,0x488u,0xa98u,0xd98u})put(voice+offset,s.outputTiming.sampleRate);
        putGain(model+0x163c,s.tremolo.depth,s.tremolo.depthTiming);
        putGain(model+0x1650,s.tremolo.level,s.tremolo.levelTiming);put(model+0x1664,std::uint8_t(1));
        RawView rawChorus(s.chorus);std::memcpy(object.data()+chorus,rawChorus.object.data(),rawChorus.object.size());
        putGain(model+0xc0,s.output,s.outputTiming);putGain(model+0xd4,s.polarity,s.polarityTiming);
        putGain(model+0x1da8,s.modelFade[0],s.modelFadeTiming);putGain(model+0x1dbc,s.modelFade[1],s.modelFadeTiming);
        put(model+0x1dd0,s.requestedModel);put(model+0x1dd4,s.currentModel);put(model+0x1dd8,std::uint8_t(s.modelPending));
        put(model+0x1de0,s.modelAlignment.delaySamples);put(model+0x1de4,s.alignmentPath);
        put(model+0x1de8,s.modelAlignment.writeIndex);put(model+0x1dec,s.modelAlignment.samples);
        put(outer+0x2030,std::uint8_t(s.currentBypass));put(outer+0x2031,std::uint8_t(s.requestedBypass));put(outer+0x2032,std::uint8_t(s.bypassPending));
        putGain(outer+0x2034,s.processedFade,s.bypassFadeTiming);putGain(outer+0x2048,s.bypassFade,s.bypassFadeTiming);
        putRing(outer+0x205c,s.bypassAlignment);
        put(0x2440,object.data()+chorus);put(0x2448,std::uint32_t(std::round(s.controls.mode)));
        const std::array<float,10> rateCurve{{0.f,.69f,.1f,1.04f,.5f,3.88f,.9f,6.99f,1.f,7.19f}};
        put(0x244c,rateCurve);
    }
    void read(ModMonoState&s){
        auto&v=s.tremolo.voice;
        v.output=get<float>(voice);v.level=get<float>(voice+4);v.phase=get<float>(voice+0x2f0);
        v.reportedPhase=get<float>(voice+0xd4);v.shiftedPhase=get<float>(voice+0xdc);
        v.wave.phase=get<float>(voice+0x14);v.wave.previousPhase=get<float>(voice+0x18);v.wave.wrap=get<std::int32_t>(voice+0x4c);
        v.slew=get<ModSlewState>(voice+0x8c);s.tremolo.depth=get<GainState>(model+0x1644);s.tremolo.level=get<GainState>(model+0x1658);
        RawView rawChorus(s.chorus);std::memcpy(rawChorus.object.data(),object.data()+chorus,rawChorus.object.size());rawChorus.read(s.chorus);
        s.output=get<GainState>(model+0xc8);s.polarity=get<GainState>(model+0xdc);
        s.modelFade[0]=get<GainState>(model+0x1db0);s.modelFade[1]=get<GainState>(model+0x1dc4);
        s.requestedModel=get<std::uint32_t>(model+0x1dd0);s.currentModel=get<std::uint32_t>(model+0x1dd4);s.modelPending=get<std::uint8_t>(model+0x1dd8);
        s.modelAlignment.writeIndex=get<std::uint32_t>(model+0x1de8);s.modelAlignment.samples=get<std::array<float,128>>(model+0x1dec);
        s.currentBypass=get<std::uint8_t>(outer+0x2030);s.requestedBypass=get<std::uint8_t>(outer+0x2031);s.bypassPending=get<std::uint8_t>(outer+0x2032);
        s.processedFade=get<GainState>(outer+0x203c);s.bypassFade=get<GainState>(outer+0x2050);getRing(outer+0x205c,s.bypassAlignment);
    }
};
}
