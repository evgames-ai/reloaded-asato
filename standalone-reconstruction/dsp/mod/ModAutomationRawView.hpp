#pragma once
#include "ModMonoRawView.hpp"
namespace reloaded::dsp::mod::reference {
struct AutomationRawView {
    static constexpr unsigned publicBase=0x2c0,tremolo=publicBase+0x2e8,gain=publicBase+0x240,chorus=publicBase+0x1878;
    alignas(32)std::array<std::uint8_t,0x2740>object{};
    std::array<std::uint8_t,0x48> module{};
    std::array<float,5> sleepingMixer{};
    template<class T>void put(unsigned at,const T&v){std::memcpy(object.data()+at,&v,sizeof(v));}
    template<class T>T get(unsigned at){T v;std::memcpy(&v,object.data()+at,sizeof(v));return v;}
    void putParameter(unsigned at,const amps::AmpParameterRamp&p,std::uintptr_t callback,unsigned owner){
        put(at,p.mode);put(at+0x28,p.target);put(at+0x2c,std::uint8_t(p.dirty));put(at+0x30,p.steps);
        put(at+0x34,p.remaining);put(at+0x38,p.increment);put(at+0x3c,p.current);
        put(at+0x18,callback);put(at+0x20,object.data()+owner);
    }
    void readParameter(unsigned at,amps::AmpParameterRamp&p){
        p.mode=get<std::uint32_t>(at);p.target=get<float>(at+0x28);p.current=get<float>(at+0x3c);
        p.increment=get<float>(at+0x38);p.steps=get<std::uint32_t>(at+0x30);p.remaining=get<std::uint32_t>(at+0x34);p.dirty=get<std::uint8_t>(at+0x2c);
    }
    explicit AutomationRawView(ModMonoState&s){
        MonoRawView mono(s);std::memcpy(object.data()+publicBase,mono.object.data(),mono.object.size());
        put(publicBase+0x2428,object.data()+gain);put(publicBase+0x2430,object.data()+tremolo);
        put(publicBase+0x2438,object.data()+gain);put(publicBase+0x2440,object.data()+chorus);
        const std::array<std::uintptr_t,7>pub{{0x1406079b0,0x140607ad0,0,0,0x140607bb0,0x140607c00,0x140607d30}};
        const std::array<std::uintptr_t,12>trem{{0x140609e00,0,0,0x140609d00,0,0,0,0,0,0,0,0}};
        const std::array<std::uintptr_t,9>ch{{0x140606500,0,0,0x1406065a0,0,0x1406065e0,0x140606610,0x140606650,0x140606690}};
        for(unsigned i=0;i<7;++i)putParameter(publicBase+i*64,s.publicParameters[i],pub[i],publicBase);
        for(unsigned i=0;i<12;++i)putParameter(tremolo+i*64,s.tremoloParameters[i],trem[i],tremolo);
        for(unsigned i=0;i<2;++i)putParameter(gain+i*64,s.gainParameters[i],i?0:0x1405815d0,gain);
        for(unsigned i=0;i<9;++i)putParameter(chorus+8+i*64,s.chorusParameters[i],ch[i],chorus);
        const auto impl=object.data();std::memcpy(module.data()+0x40,&impl,8);
        put(0xf8,sleepingMixer.data()); // generic mixer has0channels and no awake/dirty flag.
    }
    void read(ModMonoState&s){
        MonoRawView mono(s);std::memcpy(mono.object.data(),object.data()+publicBase,mono.object.size());mono.read(s);
        for(unsigned i=0;i<7;++i)readParameter(publicBase+i*64,s.publicParameters[i]);
        for(unsigned i=0;i<12;++i)readParameter(tremolo+i*64,s.tremoloParameters[i]);
        for(unsigned i=0;i<2;++i)readParameter(gain+i*64,s.gainParameters[i]);
        for(unsigned i=0;i<9;++i)readParameter(chorus+8+i*64,s.chorusParameters[i]);
        s.tremolo.nativeRate=s.publicParameters[1].current;
        s.tremolo.frequency=get<float>(publicBase+MonoRawView::voice+0xd0);
        s.tremolo.voice.increment=get<float>(publicBase+MonoRawView::voice+0x2f4);
        s.tremolo.intensity=get<float>(tremolo+0x154c);
    }
};
}
