#pragma once
#include "../ClockedChorusReferenceCase.hpp"
#include <algorithm>
#include <cmath>
#include <istream>
#include <stdexcept>
namespace reloaded::dsp::mod::cold_reference {
struct Input {std::uint32_t id,mode;float sampleRate,rate,intensity,outputDb;};
constexpr unsigned cases=40,blocks=160;
constexpr unsigned packet=16+128+16960+104;
constexpr std::array<char,8>magic{'M','O','D','C','O','L','D','1'};
template<class T>void read(std::istream&f,T&v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream&f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failed");}
template<class T>struct Guarded {std::array<std::uint8_t,64>before;alignas(32)T value{};std::array<std::uint8_t,64>after;
 Guarded(){before.fill(0xa5);after.fill(0x5a);}void check()const {if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
inline std::array<float,32> audio(unsigned c,unsigned b){std::array<float,32>x;for(unsigned j=0;j<32;++j){const auto t=float(b*32+j);x[j]=.13f*std::sin(t*.071f+float(c)*.017f)+.07f*std::cos(t*.391f);}return x;}
inline void snapshot(std::ostream&o,const Input&i,unsigned stage,const std::array<float,32>&audio,const ModChorusState&s,const ModClockState&c){
 const std::array<std::uint32_t,4>header{i.id,stage,i.mode,0x6066d0};write(o,header);write(o,audio);write(o,s);clocked_reference::writeClock(o,c);
}
inline void valid(const Input&i){if(i.id>=cases||i.mode>1||!(i.sampleRate>=22050&&i.sampleRate<=96000&&i.rate>=0&&i.rate<=1&&i.intensity>=0&&i.intensity<=1&&i.outputDb>=-24&&i.outputDb<=24))throw std::runtime_error("Input domain");}
}
