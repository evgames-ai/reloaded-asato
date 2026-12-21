#include "../RecoveredTapeSaturationNetwork.hpp"
#include <algorithm>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#ifdef TAPE_NETWORK_X86
#include "../../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failed");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32) T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
struct Audio {std::array<float,32> input,zero,drive,output;};
}
int main(int argc,char**argv){try{
if(argc!=4)throw std::runtime_error("Expected PE cases output");
#ifdef TAPE_NETWORK_X86
const reloaded::oracle::Region regions[]{
 {0x1406207b0,5301,true},{0x140581540,20,true},{0x140581560,20,true},{0x140584f40,20,true},
 {0x1415fb3d0,1,true}, // explicitly replaced below: Windows-only stack-probe shim
 {0x145ce1640,32,false},{0x145ce1660,32,false},{0x145ce16a0,32,false},{0x145ce16c0,32,false},
 {0x145ce1700,32,false},{0x145ce17a0,32,false},{0x145ce17c0,32,false},{0x145ce1820,32,false},
 {0x145ce1880,32,false},{0x145ce1960,32,false},{0x145ce1bc0,32,false}
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
// __chkstk only probes 0x42a0 bytes of stack; it does not change RAX or
// arithmetic state. Its GS:[0x10] TEB access is unavailable in Mach-O. A RET
// skips that OS-specific probe; the Mac stack is grown by normal page faults.
// This shim is outside all copied arithmetic entries and is counted separately.
const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));const auto start=0x1415fb3d0ull&~(page-1);
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Shim RW failed");
*reinterpret_cast<std::uint8_t*>(0x1415fb3d0)=0xc3;
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Shim RX failed");
using Kernel=void(__attribute__((ms_abi)) *)(void*,float**,float**,float**,void*,void*,void*);
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);
std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','T','N','N','1'})throw std::runtime_error("Magic");
std::uint32_t cases;read(in,cases);if(cases>4096)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>4096)throw std::runtime_error("Block bound");Guarded<TapeSaturationArena> arena;read(in,arena.value);write(out,blocks);
#ifdef TAPE_NETWORK_X86
 std::array<float*,10> descriptors{};float* base=arena.value.values.data();descriptors[0]=base;descriptors[1]=base+0xc0/4;
 descriptors[4]=base+0x240/4;descriptors[5]=base+0x3c0/4;descriptors[8]=base+0x540/4;descriptors[9]=base+0x5b0/4;
 float* biases=base+0x650/4;float* states[]{base+0x750/4,base+0x790/4,base+0x7d0/4};
#endif
 for(unsigned block=0;block<blocks;++block){Guarded<Audio> a;read(in,a.value);
#ifdef TAPE_NETWORK_X86
  float* inputs[]{a.value.input.data(),a.value.zero.data()};float* conditioning[]{a.value.input.data(),a.value.drive.data()};float* output=a.value.output.data();
  reinterpret_cast<Kernel>(0x1406207b0)(nullptr,inputs,conditioning,&output,descriptors.data(),&biases,states);
#else
  processTapeSaturationNetworkBlock32(a.value.input.data(),a.value.zero.data(),a.value.drive.data(),a.value.output.data(),arena.value);
#endif
  arena.check();a.check();write(out,arena.value);write(out,a.value);
 }
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cout<<"cases="<<cases<<" state/audio canaries=unchanged\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
