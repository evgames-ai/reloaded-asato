#include "../RecoveredTapePrimitives.hpp"
#include <algorithm>
#include <array>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#ifdef TAPE_PRIMITIVES_X86
#include "../../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T> void read(std::istream& in,T& v){in.read(reinterpret_cast<char*>(&v),sizeof(v));if(!in)throw std::runtime_error("Truncated input");}
template<class T> void write(std::ostream& out,const T& v){out.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!out)throw std::runtime_error("Write error");}
struct State {std::array<std::uint8_t,64> before;alignas(32) std::array<std::uint8_t,0x350> value;std::array<std::uint8_t,64> after;
State(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("State canary changed");}};
struct Audio {std::array<float,32> audio,detector;};
}
int main(int argc,char** argv){try{
if(argc!=4)throw std::runtime_error("Usage: primitives PE corpus output");
#ifdef TAPE_PRIMITIVES_X86
const reloaded::oracle::Region regions[]{
 {0x14061d0a0,2054,true},{0x1405873f0,210,true},{0x142188300,544,true},
 {0x14060d8f0,164,true},{0x140618ea0,41,true},{0x140581f40,382,true},
 {0x1403e9550,9,true},{0x1416429a8,100,true},{0x141642a0c,100,true},{0x1416464b0,73,true},
 {0x14057ed70,136,true},{0x1403e9630,11,true},{0x142193f14,577,true},
 {0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
 {0x145cdfba0,4,false},{0x145cdf7a8,4,false},{0x145cdf7e0,4,false},
 {0x145ce0338,4,false},{0x145cdf870,4,false},{0x145ce02d4,4,false},
 {0x145ce1330,16,false},{0x145ce1350,16,false},{0x145ce062c,4,false},
 {0x14530bdc8,32,false},{0x14530bde8,16,false},{0x145cdf880,4,false},
 {0x145cdf810,4,false},{0x145cdfa54,4,false},{0x145cdffc8,4,false},
 {0x145cdf8d0,4,false},{0x145ce0278,4,false},
 {0x141644c60,0x1a6,true},{0x141645120,0x3b,true},{0x141645190,8,true},{0x141645200,0x1a,true},
 {0x14530b4b4,8,false},{0x14530b4bc,8,false},{0x14530b4c4,8,false},{0x14530b4cc,8,false},
 {0x14530b4d4,8,false},{0x14530b4dc,8,false},{0x14530b540,16,false},{0x14530b550,16,false},
 {0x14530b560,16,false},{0x14530b570,16,false},{0x14530b780,8,false},{0x145311010,8,false},
 {0x145310c10,512,false},{0x14624559c,4,false,true},
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
using Gate=void(__attribute__((ms_abi))*)(void*,float*,const float*);
using Band=void(__attribute__((ms_abi))*)(void*,float**);
using Callback=void(__attribute__((ms_abi))*)(void*);
using Threshold=void(__attribute__((ms_abi))*)(void*,float);
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);
std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','T','P','R','1'})throw std::runtime_error("Bad magic");
std::uint32_t cases;read(in,cases);if(cases>4096)throw std::runtime_error("Too many cases");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){std::uint32_t kind,blocks;read(in,kind);read(in,blocks);if(kind>3||blocks==0||blocks>4096)throw std::runtime_error("Bad kind/count");State s;read(in,s.value);
std::vector<Audio> outputs(blocks);
for(auto& a:outputs){read(in,a);
#ifdef TAPE_PRIMITIVES_X86
if(kind==0)reinterpret_cast<Gate>(0x14061d0a0)(s.value.data(),a.audio.data(),a.detector.data());
else if(kind==1){float* p=a.audio.data();reinterpret_cast<Band>(0x1405873f0)(s.value.data(),&p);}
else if(kind==2)reinterpret_cast<Callback>(0x14060d8f0)(s.value.data());
else reinterpret_cast<Threshold>(0x140618ea0)(s.value.data(),a.detector[0]);
#else
if(kind==0){TapeGateState v;std::memcpy(&v,s.value.data(),sizeof(v));processTapeGateBlock32(a.audio.data(),a.detector.data(),v);std::memcpy(s.value.data(),&v,sizeof(v));}
else if(kind==1){TapeTwoBandMonoState v;std::memcpy(&v,s.value.data(),sizeof(v));processTapeTwoBandMonoBlock32(a.audio.data(),v);std::memcpy(s.value.data(),&v,sizeof(v));}
else if(kind==2){TapeHeadParameters v;std::memcpy(&v,s.value.data(),sizeof(v));setTapeHeadPanAndLevel(v,v.pan,v.level);std::memcpy(s.value.data(),&v,sizeof(v));}
else{TapeGateState v;std::memcpy(&v,s.value.data()+0x40,sizeof(v));if(!setTapeGateThresholdDb(v,a.detector[0]))throw std::runtime_error("Threshold rejected");std::memcpy(s.value.data()+0x40,&v,sizeof(v));}
#endif
s.check();}
write(out,kind);write(out,blocks);write(out,s.value);for(const auto& a:outputs)write(out,a);
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<cases<<" canaries=unchanged\n";
}catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
