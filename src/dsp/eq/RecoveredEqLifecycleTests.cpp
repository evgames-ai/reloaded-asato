#include "RecoveredEqLifecycle.hpp"
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <new>
#include <stdexcept>

namespace {
using namespace reloaded::dsp;
using namespace reloaded::dsp::eq;
bool track=false;
std::uint64_t allocations=0,deallocations=0;
unsigned checks=0;
void require(bool ok,const char* label){++checks;if(!ok)throw std::runtime_error(label);}
float asFloat(std::uint32_t word){float value;std::memcpy(&value,&word,4);return value;}
struct Golden {std::array<std::uint32_t,11> controls;std::uint32_t bypass,seed;std::array<std::uint64_t,5> hashes;};
#include "RecoveredEqLifecycleGolden.inc"
std::uint32_t randomState;
float sample() {
#if defined(__clang__)
#pragma clang fp contract(off)
#endif
    randomState^=randomState<<13;randomState^=randomState>>17;randomState^=randomState<<5;
    return -.01f+.02f*(float(randomState&65535)/65535.f);
}
std::uint64_t fingerprint(const EqBankState& state,const float (&audio)[2][32]) {
    std::uint64_t value=14695981039346656037ull;
    const auto add=[&](const void* data,std::size_t size){const auto* p=static_cast<const unsigned char*>(data);for(std::size_t i=0;i<size;++i)value=(value^p[i])*1099511628211ull;};
    add(&state,sizeof(state));add(audio,sizeof(audio));return value;
}
EqBankParameters parameters(const Golden& g) {
    EqBankParameters p;for(unsigned i=0;i<9;++i)p.bandDecibels[i]=asFloat(g.controls[i]);
    p.highpass=asFloat(g.controls[9]);p.lowpass=asFloat(g.controls[10]);p.bypassed=g.bypass!=0;return p;
}
}
void* operator new(std::size_t n){if(track)++allocations;if(void* p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void* operator new[](std::size_t n){return ::operator new(n);}
void operator delete(void* p)noexcept{if(track&&p)++deallocations;std::free(p);}
void operator delete[](void* p)noexcept{::operator delete(p);}

int main(){try{
    static_assert(sizeof(EqBankState)==2396,"Golden bank projection changed");
    const std::uint32_t endian=1;require(*reinterpret_cast<const unsigned char*>(&endian)==1,"Golden little endian profile");
    for(const auto& g:goldenCases) {
        EqBankState state;const auto p=parameters(g);prepareEqBankSourceSelected48k(p,state);
        float audio[2][32]{};require(fingerprint(state,audio)==g.hashes[0],"Original cold state golden");
        randomState=g.seed;unsigned index=1;
        for(unsigned block=0;block<200;++block) {
            std::memset(audio,0,sizeof(audio));if(block<160)for(auto& channel:audio)for(auto& v:channel)v=sample();
            processEqBankBlock32(audio[0],audio[1],state);
            if(block==0||block==74||block==149||block==199)require(fingerprint(state,audio)==g.hashes[index++],"Original cold bypass/audio golden");
        }
    }
    EqBankParameters p;EqBankState state;prepareEqBankSourceSelected48k(p,state);
    require(state.dynamic.bands[0].currentGain==0.f&&state.dynamic.bands[0].linearGain==1.f,"Tone gain starts before callback target");
    require(state.dynamic.bands[9].linearGain==0.f&&state.dynamic.bands[10].currentGain==0.f,"HP/LP unused gain remains zero");
    require(state.dynamic.cascade.channels[0][9].wet.current==1.f&&state.dynamic.cascade.channels[0][9].wet.target==0.f&&state.dynamic.cascade.channels[0][9].wet.remainingSamples==480.f,"Cutoff bypass starts source ramp");
    p.bypassed=true;prepareEqBankSourceSelected48k(p,state);
    require(state.bypass.current==0&&state.bypass.requested==1&&state.bypass.transitioning==1&&state.bypass.wet.current==1.f&&state.bypass.wet.target==0.f&&state.bypass.wet.remainingSamples==2400.f&&state.bypass.dry.current==0.f,"Cold bank bypass starts wet fade");
    p.bypassed=false;p.lowpass=7994.93359375f;prepareEqBankSourceSelected48k(p,state);
    std::array<float,32> left{},right{};for(unsigned b=0;b<1500;++b)processEqBankBlock32(left.data(),right.data(),state);
    require(state.dynamic.bands[10].currentFrequency==7994.982421875f&&state.dynamic.bands[10].frequency==7994.93359375f,"Original persistent LPF plateau");
    const auto plateau=state.dynamic.bands[10].currentFrequency;for(unsigned b=0;b<64;++b)processEqBankBlock32(left.data(),right.data(),state);
    require(state.dynamic.bands[10].currentFrequency==plateau,"Plateau persists without event");
    StereoEqParameters controls;StereoEqState combo;
    prepareStereoEq48k(controls,combo);
    require(combo.combo.banks[0].dynamic.bands[9].linearGain==1.f&&combo.combo.banks[0].dynamic.bands[10].currentGain==1.f,"Legacy prepare retains its existing HP/LP gain profile");
    for(unsigned i=0;i<3;++i)prepareEqBankSourceSelected48k(controls.banks[i],combo.combo.banks[i]);
    for(unsigned n=0;n<8;++n){setStereoEqParameters(controls,combo);processStereoEqBlock32(left.data(),right.data(),combo);}
    bool cutoffGainsPreserved=true;
    for(const auto& bank:combo.combo.banks)for(unsigned i=9;i<11;++i)
        cutoffGainsPreserved&=bank.dynamic.bands[i].linearGain==0.f&&bank.dynamic.bands[i].currentGain==0.f;
    require(cutoffGainsPreserved,"Duplicate snapshots preserve source HP/LP zero gains");
    require(combo.combo.banks[0].dynamic.cascade.channels[0][9].wet.remainingSamples==224.f,"Duplicate snapshots do not restart source cutoff ramp");
    track=true;
    for(unsigned n=0;n<128;++n){const auto control=parameters(goldenCases[n%16]);prepareEqBankSourceSelected48k(control,state);processEqBankBlock32(left.data(),right.data(),state);}
    track=false;require(allocations==0&&deallocations==0,"RT cold prepare no new/delete");
    std::cout<<"{\"passed\":true,\"checks\":"<<checks<<",\"originalGoldenCases\":16,\"originalGoldenStateAudioFingerprints\":80,\"rtIterations\":128,\"new\":"<<allocations<<",\"delete\":"<<deallocations<<"}\n";
}catch(const std::exception& e){track=false;std::cerr<<e.what()<<'\n';return 1;}}
