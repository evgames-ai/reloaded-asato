#pragma once
#include "../RecoveredTapeCore.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <istream>
#include <ostream>
#include <stdexcept>

namespace tape_lifecycle_reference {
using namespace reloaded::dsp::timefx::tape;
using Readers=std::array<TapeFractionalReader,4>;
using Audio=std::array<float,64>;
constexpr std::array<char,8> magic{'T','A','P','E','L','I','F','1'};
struct CaseHeader {std::uint32_t id,events;float sampleRate;std::uint32_t profile;};
struct Event {std::uint32_t operation,saveFullRing;Audio input;}; // 0 prepare,1 reset,2 audio
struct SnapshotHeader {std::uint32_t caseID,event,operation,ringSamples;};
template<class T>void read(std::istream&f,T&v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream&f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Output failed");}
template<class T>struct Guarded {
 std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
 Guarded(){before.fill(0xa5);after.fill(0x5a);}
 void check()const {if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}
};
inline void bind(TapeCoreState&s,TapeSaturationArena&a,Readers&r,float*ring,
                 const float*wow,const float*flutter){
 // Owned storage only. No original constructor, allocation, callback or math.
 float*b=a.values.data();s.saturation.arenaVector={b,b+596,b+596};
 s.saturation.weights[0]=b;s.saturation.weights[1]=b+0xc0/4;
 s.saturation.weights[4]=b+0x240/4;s.saturation.weights[5]=b+0x3c0/4;
 s.saturation.weights[8]=b+0x540/4;s.saturation.weights[9]=b+0x5b0/4;
 s.saturation.biases=b+0x650/4;s.saturation.states={b+0x750/4,b+0x790/4,b+0x7d0/4};
 s.modulation.model.wowTable=wow;s.modulation.model.flutterTable=flutter;
 s.modulation.ring=s.modulation.ringStorage.data();s.ring.samples=ring;
 for(unsigned j=0;j<4;++j){s.readers[j]=&r[j];r[j].ring=&s.ring;}
}
inline void canonical(TapeCoreState&s,Readers&r){
 s.saturation.arenaVector.fill(nullptr);s.saturation.weights.fill(nullptr);s.saturation.biases=nullptr;s.saturation.states.fill(nullptr);
 s.modulation.model.wowTable=s.modulation.model.flutterTable=nullptr;s.modulation.ring=nullptr;s.ring.samples=nullptr;s.readers.fill(nullptr);
 for(auto&v:r)v.ring=nullptr;
}
inline void validate(const CaseHeader&h,const TapeCoreState&s,const Readers&r){
 const auto fs=h.sampleRate;
 if(!(std::isfinite(fs)&&fs>=22050&&fs<=96000&&s.ring.sampleRate==fs))throw std::runtime_error("No-reallocation precondition violated");
 const int expected=32-static_cast<std::int32_t>((fs*-2500.0f)*.001f);
 if(s.ring.size!=expected||s.ring.writeIndex<0||s.ring.writeIndex>=s.ring.size||s.modulation.ringSize!=768||s.modulation.writeIndex>=768)throw std::runtime_error("Storage bounds");
 if(!(h.events>=1&&h.events<=64&&s.modulation.model.shape>=0&&s.modulation.model.shape<=1))throw std::runtime_error("Case bounds");
 for(const auto&v:r)if(!(std::isfinite(v.upTime)&&v.upTime>0&&std::isfinite(v.downTime)&&v.downTime>0&&v.currentMilliseconds>=16&&v.currentMilliseconds<=2500&&v.targetMilliseconds>=16&&v.targetMilliseconds<=2500&&v.lastMilliseconds>=16&&v.lastMilliseconds<=2500))throw std::runtime_error("Reader domain");
 const auto&m=s.modulation.model;
 if(m.wowTableSize!=9805||m.flutterTableSize!=9805||m.flutterTableSizeCopy!=9805||m.wowTableIndex<0||m.wowTableIndex>=9805||m.flutterTableIndex>=9805||m.wowPointIndex>=4)throw std::runtime_error("Table bounds");
}
inline void checkPointers(const TapeCoreState&s,const TapeSaturationArena&a,const Readers&r,
 const float*ring,const float*wow,const float*flutter){
 const float*b=a.values.data();
 const std::array<float*,3> arena{const_cast<float*>(b),const_cast<float*>(b+596),const_cast<float*>(b+596)};
 if(s.ring.samples!=ring||s.modulation.ring!=s.modulation.ringStorage.data()||s.modulation.model.wowTable!=wow||s.modulation.model.flutterTable!=flutter||s.saturation.arenaVector!=arena||s.saturation.biases!=b+0x650/4)throw std::runtime_error("Owned pointer changed");
 constexpr unsigned wi[]{0,1,4,5,8,9},offset[]{0,0xc0/4,0x240/4,0x3c0/4,0x540/4,0x5b0/4};
 for(unsigned j=0;j<6;++j)if(s.saturation.weights[wi[j]]!=b+offset[j])throw std::runtime_error("Weight pointer changed");
 for(unsigned j:{2u,3u,6u,7u})if(s.saturation.weights[j]!=nullptr)throw std::runtime_error("Unused pointer changed");
 for(unsigned j=0;j<3;++j)if(s.saturation.states[j]!=b+(0x750+j*0x40)/4)throw std::runtime_error("State pointer changed");
 for(unsigned j=0;j<4;++j)if(s.readers[j]!=&r[j]||r[j].ring!=&s.ring)throw std::runtime_error("Reader pointer changed");
}
}
