#pragma once
#include "CompMonoRawView.hpp"
#include "../amps/RecoveredAmpPower.hpp"

namespace reloaded::oracle::comp_reference {
// The real inline scheduler1421630b0 is exercised with a zero-channel buffer
// descriptor and a sleeping, zero-channel generic wet/dry object. It reaches
// the real5fce20 tail but invokes no lifecycle callback or audio device code.
struct ControlRawView {
    RawView audio;
    alignas(32) std::array<std::uint8_t,0x1488> module{};
    std::array<std::uint8_t,0x48> wrapper{};
    std::array<float,3> sleepingWet{};
    explicit ControlRawView(CompMonoState& s):audio(s){
        std::memcpy(module.data()+0x2c0,audio.object.data(),audio.object.size());
        auto* origin=module.data()+0x2c0;
        auto* modulePointer=module.data();std::memcpy(wrapper.data()+0x40,&modulePointer,8);
        put(0xf8,sleepingWet.data());
        static constexpr std::uint64_t publicCallbacks[]{0x140580f00,0x140580f10,0x1405f7c00,0x1405f7ca0,0x1405f7cb0};
        static constexpr std::uint64_t wetCallbacks[]{0x1405f7600,0x1405f7620,0x1405f7610,0x1405f7770,0x1405f77b0};
        for(unsigned i=0;i<5;++i){
            putRamp(0x2c0+i*64,s.parameters[i],publicCallbacks[i],origin);
            putRamp(0x4e8+i*64,s.wetParameters[i],wetCallbacks[i],module.data()+0x4e8);
        }
        put(0x2c0+0x88,0.f);put(0x2c0+0x8c,1.f);put(0x2c0+0x90,1.f);
        putRamp(0xe78,s.compressionParameter,0x1405f73c0,module.data()+0xe78);
        putRamp(0x6b0,s.toneParameter,0x1405f8d30,module.data()+0x6b0);
        putRamp(0xc90,s.upperGainParameter,0x140586cb0,module.data()+0xc50);
        putRamp(0xae8,s.lowerGainParameter,0x140586cb0,module.data()+0xaa8);
        static constexpr std::array<float,26> identity{{0.f,0.f,.01f,.01f,.05f,.05f,.1f,.1f,.2f,.2f,.3f,.3f,
            .4f,.4f,.5f,.5f,.6f,.6f,.7f,.7f,.8f,.8f,.9f,.9f,1.f,1.f}};
        put(0x748,identity);
        for(unsigned i=0;i<2;++i){const unsigned group=i?0xaa8:0xc50;
            put(group+0x140,s.wet.shelfTiming.sampleRate);
            put(group+0x194,1000.f);put(group+0x198,.7f);
            put(group+0x19c,amps::pow10ForAudio((i?s.lowerGainDb:s.upperGainDb)*.05f));
            put(group+0x1a0,i?6u:8u);put(group+0x1a4,std::uint8_t(0));
        }
    }
    template<class T>void put(unsigned at,const T&v){std::memcpy(module.data()+at,&v,sizeof(v));}
    template<class T>T get(unsigned at)const{T v;std::memcpy(&v,module.data()+at,sizeof(v));return v;}
    void putRamp(unsigned at,const amps::AmpParameterRamp& p,std::uint64_t callback,void* self){
        put(at,p.mode);put(at+0x18,callback);put(at+0x20,self);put(at+0x28,p.target);put(at+0x2c,std::uint8_t(p.dirty));
        put(at+0x30,p.steps);put(at+0x34,p.remaining);put(at+0x38,p.increment);put(at+0x3c,p.current);
    }
    void getRamp(unsigned at,amps::AmpParameterRamp& p)const{
        p.mode=get<std::uint32_t>(at);p.target=get<float>(at+0x28);p.dirty=get<std::uint8_t>(at+0x2c);
        p.steps=get<std::uint32_t>(at+0x30);p.remaining=get<std::uint32_t>(at+0x34);p.increment=get<float>(at+0x38);p.current=get<float>(at+0x3c);
    }
    void event(unsigned id,float value){using Set=void(__attribute__((ms_abi))*)(void*,float);
        reinterpret_cast<Set>(0x14057a640)(module.data()+0x2c0+id*64,value);
    }
    void tick(){using Tick=void(__attribute__((ms_abi))*)(void*,void*);std::array<std::uintptr_t,2> zeroChannels{};
        reinterpret_cast<Tick>(0x1421630b0)(wrapper.data(),zeroChannels.data());
    }
    void process(float* samples){using Process=void(__attribute__((ms_abi))*)(void*,float**);
        reinterpret_cast<Process>(0x1405f89d0)(module.data()+0x400,&samples);
    }
    void read(CompMonoState& s){
        std::memcpy(audio.object.data(),module.data()+0x2c0,audio.object.size());audio.read(s);
        for(unsigned i=0;i<5;++i){getRamp(0x2c0+i*64,s.parameters[i]);getRamp(0x4e8+i*64,s.wetParameters[i]);}
        getRamp(0xe78,s.compressionParameter);getRamp(0x6b0,s.toneParameter);
        getRamp(0xc90,s.upperGainParameter);getRamp(0xae8,s.lowerGainParameter);
        s.controls={s.parameters[0].current,s.parameters[1].current,s.parameters[2].current,s.parameters[3].current,s.parameters[4].current};
        s.wet.compression=get<float>(0xf70);s.blend=get<float>(0x1000);
        s.upperGainDb=s.upperGainParameter.current;s.lowerGainDb=s.lowerGainParameter.current;
    }
};
}
