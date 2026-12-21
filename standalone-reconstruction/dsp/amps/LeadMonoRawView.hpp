#pragma once
#include "RecoveredLeadMono.hpp"
#include <cstdint>
#include <cstring>
#include <type_traits>
namespace reloaded::oracle::amp_reference {
using namespace reloaded::dsp;
using namespace reloaded::dsp::amps;

#include "LeadCompensationData.inc"
struct LeadMonoRawView {
    alignas(32) std::array<std::uint8_t,0x1920> object {};
    std::array<std::uint32_t,3> dimensions {{2,2,2}};
    std::array<float,64> alternateScratchFront {},alternateScratchBack {};
    template<class T>void put(unsigned at,T value){std::memcpy(object.data()+at,&value,sizeof(value));}
    template<class T>T get(unsigned at)const {T value;std::memcpy(&value,object.data()+at,sizeof(value));return value;}
    void gain(unsigned at,const GainState& value,const GainTiming& timing) {
        put(at,timing.sampleRate);put(at+4,timing.smoothingMilliseconds);
        put(at+8,value.current);put(at+12,value.target);put(at+16,value.remainingSamples);
    }
    template<class Model,class State>
    void stage(unsigned at,bool front,const Model& model,State& state) {
        const unsigned base=at+(front?0x200:0x100),hyper=at+(front?0x2a0:0x1a0);
        put(base+0x18,model.network.input.data());put(base+0x20,model.network.recurrentFirst.data());
        if constexpr(std::is_same_v<State,LeadAlternateState>) {
            put(base+0x28,model.network.inputHigher.data());put(base+0x30,model.network.recurrentHigher.data());
            put(base+0x70,state.recurrent.targetScale.data());put(base+0x78,state.recurrent.targetBias.data());
            put(base+0x80,state.recurrent.scale.data());put(base+0x88,state.recurrent.bias.data());
            put(base+0x98,front?alternateScratchFront.data():alternateScratchBack.data());
        }else{
            put(base+0x28,model.network.inputUpper.data());put(base+0x30,model.network.recurrentUpper.data());
            put(base+0x70,state.condition.targetScale.data());put(base+0x78,state.condition.targetOffset.data());
            put(base+0x80,state.condition.currentScale.data());put(base+0x88,state.condition.currentOffset.data());
            put(base+0x98,state.recurrent.scratch.data());
        }
        put(base+0x38,model.network.output.data());put(base+0x40,model.network.biases.data());
        put(base+0x48,model.network.outputBias);put(base+0x50,model.scaleMatrix.data());put(base+0x58,model.scaleBias.data());
        put(base+0x60,model.offsetMatrix.data());put(base+0x68,model.offsetBias.data());put(base+0x90,state.recurrent.hidden.data());
        put(hyper,model.hyperWeights.data());put(hyper+8,model.hyperBias.data());put(hyper+16,state.hyperScratch.data());
        std::memcpy(object.data()+at+(front?0x334:0x1c8),state.features.data(),128);
        if(front){put(at+0x2b8,model.embeddings.data());put(at+0x2c0,dimensions.data());}
    }
    explicit LeadMonoRawView(LeadMonoState& s) {
        stage(0x730,true,leadFrontModelData(),s.front);stage(0x430,false,leadBackModelData(),s.back);
        stage(0x1278,true,leadAlternateFrontModelData(),s.alternateFront);
        stage(0xf78,false,leadAlternateBackModelData(),s.alternateBack);
        using Callback=void(__attribute__((ms_abi))*)(void*,float);
        using Power=float(__attribute__((ms_abi))*)(float,float);
        const auto pow=reinterpret_cast<Power>(0x141644c60ull);
        const auto callback=[&](std::uint64_t fn,unsigned at,float value){reinterpret_cast<Callback>(fn)(object.data()+at,value);};
        // The raw remap callback writes both branch parameter targets.
        alignas(32) std::array<std::uint8_t,0x1300> controller{};
        reinterpret_cast<Callback>(0x140594900ull)(controller.data(),s.controls.gain);
        float gainControl;std::memcpy(&gainControl,controller.data()+0x5d0,4);
        const std::array<float,5> controls{{s.controls.volume,s.controls.treble,s.controls.middle,s.controls.bass,gainControl}};
        s.frontControls=controls;
        s.backControls={{s.controls.presence,s.controls.master,s.controls.volume,s.controls.internalContinuous}};
        for(unsigned branch=0;branch<2;++branch) {
            const unsigned front=branch?0x1278:0x730,back=branch?0xf78:0x430;
            const auto& fc=branch?alternateFrontCurve:normalFrontCurve;
            const auto& pre=branch?alternateBackPreCurve:normalBackPreCurve;
            const auto& post=branch?alternateBackPostCurve:normalBackPostCurve;
            std::memcpy(object.data()+front+0x3b4,fc.data(),88);
            std::memcpy(object.data()+back+0x248,post.data(),88);
            std::memcpy(object.data()+back+0x2a4,pre.data(),88);
            for(unsigned i=0;i<5;++i)callback(0x140592210ull+(i?0x40+(i-1)*0x10:0),front,controls[i]);
            const std::array<float,3> categories{{s.controls.shift,s.controls.bright,s.controls.internalBoolean}};
            for(unsigned i=0;i<3;++i)callback(0x140592290ull+i*0x10,front,categories[i]);
            put(back+0x1b8,s.backControls[0]);put(back+0x1c4,s.backControls[3]);
            callback(branch?0x1405923a0ull:0x1405935f0ull,back,s.backControls[1]);
            callback(branch?0x1405923e0ull:0x140593630ull,back,s.backControls[2]);
            s.frontGain[branch]=get<float>(front+0x40c);
            s.backPreGain[branch]=get<float>(back+(branch?0x2a0:0x2fc));
            s.backPostGain[branch]=get<float>(back+(branch?0x2fc:0x2a0));
            const unsigned output=branch?0xf08:0x3c0;
            gain(output,s.outputGain[branch],s.outputTiming);gain(output+20,s.polarityGain[branch],s.polarityTiming);
            gain(0x16d0+20*branch,s.pathFade[branch],s.fadeTiming);
        }
        put(0xb80,pow(10.f,-.35f));put(0x428,pow(10.f,0x1.cccccep-1f));
        put(0x16c8,pow(10.f,-.4f));put(0xf70,pow(10.f,.85f));
        put(0x16f8,s.requestedPath);put(0x16fc,s.currentPath);put(0x1700,s.pathTransition);
        put(0x1708,s.alignment.delaySamples);put(0x170c,s.alignmentPath);put(0x1710,s.alignment.writeIndex);
        std::memcpy(object.data()+0x1714,s.alignment.samples.data(),512);
    }
    void read(LeadMonoState& s) {
        std::memcpy(s.front.features.data(),object.data()+0xa64,128);
        std::memcpy(s.back.features.data(),object.data()+0x5f8,128);
        std::memcpy(s.alternateFront.features.data(),object.data()+0x15ac,128);
        std::memcpy(s.alternateBack.features.data(),object.data()+0x1140,128);
        for(unsigned i=0;i<2;++i) {
            std::memcpy(&s.outputGain[i],object.data()+(i?0xf10:0x3c8),12);
            std::memcpy(&s.polarityGain[i],object.data()+(i?0xf24:0x3dc),12);
            std::memcpy(&s.pathFade[i],object.data()+0x16d8+20*i,12);
        }
        s.requestedPath=get<std::uint32_t>(0x16f8);s.currentPath=get<std::uint32_t>(0x16fc);
        s.pathTransition=get<std::uint32_t>(0x1700)&0xffu;
        s.alignment.writeIndex=get<std::uint32_t>(0x1710);
        std::memcpy(s.alignment.samples.data(),object.data()+0x1714,512);
    }
};
}
