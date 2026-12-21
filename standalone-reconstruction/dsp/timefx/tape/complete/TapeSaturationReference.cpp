#include "../RecoveredTapeSaturation.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef TAPE_SATURATION_X86
#include "../../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failed");}
template<class T>struct Guarded{std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
void canonicalize(TapeSaturationState& s){s.arenaVector.fill(nullptr);s.weights.fill(nullptr);s.biases=nullptr;s.states.fill(nullptr);}
}
int main(int argc,char**argv){try{
if(argc!=4)throw std::runtime_error("Expected PE cases output");
#ifdef TAPE_SATURATION_X86
const reloaded::oracle::Region regions[]{
 {0x140619660,3998,true},{0x14061a600,1343,true},{0x140618ed0,929,true},{0x14061eeb0,2891,true},
 {0x1405ab190,188,true},{0x1405ab250,188,true},{0x1421460a0,103,true},
 {0x1406207b0,5301,true},{0x140581540,20,true},{0x140581560,20,true},{0x140584f40,20,true},
 {0x1415fb3d0,1,true}, // only stack-probe shim; arithmetic entry bytes unmodified
 {0x140581f40,382,true},{0x14057ed70,136,true},{0x1403e9550,9,true},
 {0x1416429a8,100,true},{0x141642a0c,100,true},{0x1416464b0,73,true},
 {0x1403e9630,11,true},{0x142193f14,577,true},{0x14044f710,5,true},{0x142194558,101,true},{0x1416463d8,213,true},
 {0x145cdf768,0x2480,false},{0x14530bdc8,32,false},{0x14530bde8,16,false},
 {0x145a49040,0x800,false},{0x1459a6d08,64,false}
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));const auto start=0x1415fb3d0ull&~(page-1);
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Shim RW failed");
*reinterpret_cast<std::uint8_t*>(0x1415fb3d0)=0xc3;
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Shim RX failed");
using Kernel=void(__attribute__((ms_abi)) *)(void*,float**);
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8>magic;read(in,magic);
if(magic!=std::array<char,8>{'N','D','S','P','T','S','A','1'})throw std::runtime_error("Magic");
std::uint32_t cases;read(in,cases);if(cases>4096)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>4096)throw std::runtime_error("Block bound");
 Guarded<TapeSaturationState>s;Guarded<TapeSaturationArena>a;read(in,s.value);read(in,a.value);write(out,blocks);bindTapeSaturationStorage(s.value,a.value);
 for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,32>>audio;read(in,audio.value);
#ifdef TAPE_SATURATION_X86
 float* p=audio.value.data();reinterpret_cast<Kernel>(0x140619660)(&s.value,&p);
#else
 processTapeSaturationBlock32(audio.value.data(),s.value,a.value);
#endif
 s.check();a.check();audio.check();auto copy=s.value;canonicalize(copy);write(out,copy);write(out,a.value);write(out,audio.value);
 }
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cout<<"cases="<<cases<<" state/arena/audio canaries=unchanged\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
