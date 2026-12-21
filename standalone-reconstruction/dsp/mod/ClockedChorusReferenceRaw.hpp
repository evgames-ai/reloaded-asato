#pragma once
#include "ModChorusRawView.hpp"
#include "RecoveredModClock.hpp"
#include <stdexcept>

namespace reloaded::dsp::mod::clocked_reference {
// NEW view; the legacy RawView source and legacy fixture format stay intact.
// Only copies numeric state and legitimate PE vtable addresses. Constructors,
// original allocation and external timer objects are never called/created.
class OriginalChorus {
    static constexpr unsigned clock=0x3c0,timer=clock+0x10;
    std::array<std::uint64_t,4> before{{0x3141592653589793ull,0x3141592653589793ull,0x3141592653589793ull,0x3141592653589793ull}};
    reloaded::dsp::mod::reference::RawView raw;
    std::array<std::uint64_t,4> after{{0x2718281828459045ull,0x2718281828459045ull,0x2718281828459045ull,0x2718281828459045ull}};
    struct GuardedSource {
        std::array<std::uint64_t,4> front{{0x8badc0ffee123456ull,0x8badc0ffee123456ull,0x8badc0ffee123456ull,0x8badc0ffee123456ull}};
        ModSourceClock source;
        std::array<std::uint64_t,4> back{{0x8badc0ffee654321ull,0x8badc0ffee654321ull,0x8badc0ffee654321ull,0x8badc0ffee654321ull}};
    } guarded;
    template<class T>void put(unsigned at,const T& value){raw.put(at,value);}
    template<class T>T get(unsigned at){return raw.get<T>(at);}
public:
    OriginalChorus(ModChorusState& chorus,const ModClockState& s):raw(chorus){
        const auto& c=s.timer;
        put(timer,std::uint64_t(0x145cd8e90)); // Actual BeatTimerEngine vtable, R-only mapping.
        put(timer+8,c.sampleRate);put(timer+16,c.bpm);put(timer+24,c.samplesPerMinute);
        put(timer+32,c.rateScale);put(timer+36,c.tempoScale);put(timer+40,std::uint8_t(c.tempoDirty));
        put(timer+48,c.baseTicks);put(timer+56,c.baseFrames);put(timer+64,c.offsetFrames);put(timer+72,s.seekOriginTicks);
        // Embedded primary seek event/node and its real source callable.
        put(timer+0x68,std::uint64_t(0x145cd8ff0));
        put(timer+0x78,std::uint64_t(0x145cd9228));
        put(timer+0x80,raw.object.data()+timer);
        put(timer+0xb0,raw.object.data()+timer+0x78);
        // No secondary/external beat timers; retain the real subobject vtable.
        put(timer+0xc8,std::uint64_t(0x145cd8dd0));
        put(timer+0xd8,raw.object.data()+timer+0xc8);
        put(timer+0xe0,std::uint64_t(0x145cd8ff0));
        put(clock,s.sampleRate);put(clock+0x150,s.freeHertz);put(clock+0x154,s.syncHertz);
        put(clock+0x158,s.phaseOffset);put(clock+0x15c,std::uint8_t(s.synced));
        put(clock+0x160,s.periodTicks);put(clock+0x168,s.phase);put(clock+0x16c,s.increment);put(clock+0x170,s.resetPhase);
        put(0x3a8,s.freeHertz);put(0x3ac,s.increment);
    }
    void process(std::array<float,32>& audio,const ModSourceClock* source,float rate,float intensity){
        guarded.source=source?*source:ModSourceClock{};
        const auto copy=guarded.source;
        put(clock+8,source?&guarded.source:nullptr);put(0x688,rate);put(0x68c,intensity);
        float* pointer=audio.data();
        using Function=void(__attribute__((ms_abi))*)(void*,float**);
        reinterpret_cast<Function>(0x1406071c0)(raw.object.data(),&pointer);
        if(pointer!=audio.data())throw std::runtime_error("Audio pointer modified");
        if(std::memcmp(&guarded.source,&copy,sizeof(copy)))throw std::runtime_error("Context modified");
        for(auto v:before)if(v!=0x3141592653589793ull)throw std::runtime_error("Raw front canary");
        for(auto v:after)if(v!=0x2718281828459045ull)throw std::runtime_error("Raw back canary");
        for(auto v:guarded.front)if(v!=0x8badc0ffee123456ull)throw std::runtime_error("Context front canary");
        for(auto v:guarded.back)if(v!=0x8badc0ffee654321ull)throw std::runtime_error("Context back canary");
        if(get<void*>(timer+0x58)||get<void*>(timer+0xb8)||get<void*>(timer+0xc0)||get<void*>(timer+0xd0))
            throw std::runtime_error("Unexpected surviving timer event");
        if(get<std::uint64_t>(timer)!=0x145cd8e90||get<std::uint64_t>(timer+0x78)!=0x145cd9228)
            throw std::runtime_error("Vtable modified");
    }
    void read(ModChorusState& chorus,ModClockState& s){
        raw.read(chorus);
        auto& c=s.timer;
        c.sampleRate=get<double>(timer+8);c.bpm=get<double>(timer+16);c.samplesPerMinute=get<double>(timer+24);
        c.rateScale=get<std::uint32_t>(timer+32);c.tempoScale=get<std::uint32_t>(timer+36);c.tempoDirty=get<std::uint8_t>(timer+40);
        c.baseTicks=get<std::int64_t>(timer+48);c.baseFrames=get<std::int64_t>(timer+56);c.offsetFrames=get<std::int32_t>(timer+64);
        s.seekOriginTicks=get<std::int64_t>(timer+72);s.sampleRate=get<float>(clock);s.freeHertz=get<float>(clock+0x150);
        s.syncHertz=get<float>(clock+0x154);s.phaseOffset=get<float>(clock+0x158);s.synced=get<std::uint8_t>(clock+0x15c);
        s.periodTicks=get<std::int64_t>(clock+0x160);s.phase=get<float>(clock+0x168);s.increment=get<float>(clock+0x16c);s.resetPhase=get<float>(clock+0x170);
    }
};
}
