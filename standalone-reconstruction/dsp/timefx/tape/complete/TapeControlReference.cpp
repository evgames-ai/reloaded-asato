#include "../RecoveredTapeControls.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef TAPE_CONTROL_X86
#include "../../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T>void read(std::istream&f,T&v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream&f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Output failed");}
struct State{std::array<std::uint8_t,64>before;TapeDelayObject value;std::array<std::uint8_t,64>after;
State(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
}
int main(int argc,char**argv){try{
if(argc!=4)throw std::runtime_error("Expected PE input output");
#ifdef TAPE_CONTROL_X86
const reloaded::oracle::Region regions[]{
 {0x14061b160,1177,true},{0x14061b730,94,true},{0x14057a640,75,true},{0x1405225a0,16,true},
 {0x14058ce20,129,true},{0x14058ceb0,129,true},{0x14058def0,129,true},
 {0x14057ed70,136,true},{0x1403e9550,9,true},{0x1403e9630,11,true},
 {0x142193f14,577,true},{0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
 {0x1416429a8,100,true},{0x141642a0c,100,true},{0x1416464b0,73,true},
 {0x142178ae0,175,true},{0x142194160,1014,true},{0x142193990,679,true},
 {0x145ce3710,0x260,false},{0x14530f5c0,129*4,false},{0x145ce43c0,129*4,false},
 {0x145ce45d0,129*4,false},{0x145310c10,512,false},{0x14624559c,4,false,true},
 {0x145cdf768,0x2480,false},{0x14530bdc8,32,false},{0x14530bde8,16,false}
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
using Callback=void(__attribute__((ms_abi)) *)(void*,float);
const std::uintptr_t entries[]{0x14061b160,0x14061b230,0x14061b260,0x14061b270,0x14061b290,0x14061b2b0,
 0x14061b2d0,0x14061b310,0x14061b360,0x14061b4b0,0x14061b520,0x14061b5f0,0,0x14061b730};
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8>magic;read(in,magic);
if(magic!=std::array<char,8>{'N','D','S','P','T','C','B','1'})throw std::runtime_error("Magic");std::uint32_t cases;read(in,cases);if(cases>8192)throw std::runtime_error("Case count");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){unsigned index;float value;State state;read(in,index);read(in,value);read(in,state.value);if(index>13||index==12)throw std::runtime_error("Callback index");initializeRecoveredTapeProfileTables(&state.value);
#ifdef TAPE_CONTROL_X86
 reinterpret_cast<Callback>(entries[index])(&state.value,value);
#else
 if(!applyRecoveredTapeControllerCallback(&state.value,index,value))throw std::runtime_error("Callback refused");
#endif
 state.check();write(out,index);write(out,value);write(out,state.value);
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cout<<"cases="<<cases<<" canaries=unchanged\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
