#include "../RecoveredTapeCore.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#ifdef TAPE_CORE_X86
#include "../../../ReviewedPeImage.hpp"
#include "../../../amps/AmpFarLiteralReference.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
template<class T>void read(std::istream&f,T&v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream&f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failed");}
template<class T>struct Guarded {std::array<std::uint8_t,64>before;alignas(32)T value;std::array<std::uint8_t,64>after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
using Readers=std::array<TapeFractionalReader,4>;
void canonical(TapeCoreState&s,Readers&r){s.saturation.arenaVector.fill(nullptr);s.saturation.weights.fill(nullptr);s.saturation.biases=nullptr;s.saturation.states.fill(nullptr);
 s.modulation.model.wowTable=s.modulation.model.flutterTable=nullptr;s.modulation.ring=nullptr;s.ring.samples=nullptr;s.readers.fill(nullptr);for(auto& x:r)x.ring=nullptr;}
void bind(TapeCoreState&s,TapeSaturationArena&a,Readers&r,float*ring){bindTapeSaturationStorage(s.saturation,a);bindTapeWowFlutterStorage(s.modulation);s.ring.samples=ring;for(unsigned j=0;j<4;++j){s.readers[j]=&r[j];r[j].ring=&s.ring;}}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);std::array<char,8>magic{'N','D','S','P','T','C','R','1'};write(out,magic);std::uint32_t count=72;write(out,count);
 for(unsigned n=0;n<count;++n){TapeDelayCore core;const float rate=std::array<float,4>{22050,44100,48000,96000}[n%4];
 const float ms=std::array<float,6>{16,32,80,250,500,2500}[n%6];const unsigned mode=(n/4)%4;const float w=float(n%5)*.25f;
 if(!core.prepare(rate,ms,mode,w,float(n%6)*19.0f,float(n%5)*.25f,float((n/5)%5)*.25f,float((n/7)%5)*.25f))throw std::runtime_error("Fixture prepare failed");
 auto state=core.state();auto arena=core.saturationArena();Readers readers;for(unsigned j=0;j<4;++j)readers[j]=*state.readers[j];
 std::vector<float>ring(state.ring.samples,state.ring.samples+state.ring.size);
 const bool stream=n>=64;std::uint32_t blocks=stream?4096:4;
 if(!stream){state.ring.writeIndex=std::array<int,4>{0,1,state.ring.size-32,state.ring.size-1}[n%4];for(unsigned j=0;j<ring.size();++j)ring[j]=float(std::sin(double(j+n)*.731)*.1);}
 canonical(state,readers);write(out,blocks);write(out,state);write(out,arena);write(out,readers);
 out.write(reinterpret_cast<const char*>(ring.data()),ring.size()*4);
 for(unsigned b=0;b<blocks;++b){std::array<float,64>audio;
 for(unsigned j=0;j<32;++j){const unsigned t=b*32+j;float x;
 if(n%4==0)x=t==0?1.0f:0.0f;else if(n%4==1)x=.1f;else if(n%4==2)x=float(.3*std::sin(t*.131));else x=float(.2*std::sin(t*2.731)+.1*std::sin(t*.341));
 audio[j]=x;audio[32+j]=(n%3==0?-1.0f:.7f)*x;}
 write(out,audio);}
 }
}
}
int main(int argc,char**argv){try{
if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}
if(argc!=4)throw std::runtime_error("Expected PE cases output");
#ifdef TAPE_CORE_X86
const reloaded::oracle::Region regions[]{
#include "CoreReferenceRegions.inc"
};
reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
reloaded::oracle::AmpFarLiteralReference far(argv[1]);
const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));const auto start=0x1415fb3d0ull&~(page-1);
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Shim RW failed");
*reinterpret_cast<std::uint8_t*>(0x1415fb3d0)=0xc3;
if(mprotect(reinterpret_cast<void*>(start),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Shim RX failed");
using Kernel=void(__attribute__((ms_abi)) *)(void*,float**);
#endif
std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8>magic;read(in,magic);
if(magic!=std::array<char,8>{'N','D','S','P','T','C','R','1'})throw std::runtime_error("Magic");
std::uint32_t cases;read(in,cases);if(cases>512)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>8192)throw std::runtime_error("Block bound");
 Guarded<TapeCoreState>s;Guarded<TapeSaturationArena>a;Guarded<Readers>readers;read(in,s.value);read(in,a.value);read(in,readers.value);
 const auto count=s.value.ring.size;if(count<2048||count>240032||s.value.ring.writeIndex<0||s.value.ring.writeIndex>=count)throw std::runtime_error("Ring bounds");
 std::vector<float>ring(count+32);std::fill_n(ring.data(),16,12345.0f);std::fill_n(ring.data()+16+count,16,-12345.0f);in.read(reinterpret_cast<char*>(ring.data()+16),count*4);if(!in)throw std::runtime_error("Ring truncated");
 bind(s.value,a.value,readers.value,ring.data()+16);
#ifdef TAPE_CORE_X86
 s.value.modulation.model.wowTable=reinterpret_cast<const float*>(0x145c65810ull);s.value.modulation.model.flutterTable=reinterpret_cast<const float*>(0x145c6f150ull);
#endif
 std::vector<std::array<float,64>>audio(blocks);
 for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,64>>x;read(in,x.value);
#ifdef TAPE_CORE_X86
 float* channels[]{x.value.data(),x.value.data()+32};reinterpret_cast<Kernel>(0x14061e5e0)(&s.value,channels);
#else
 processTapeCoreBlock32(x.value.data(),x.value.data()+32,s.value,a.value);
#endif
 s.check();a.check();readers.check();x.check();audio[b]=x.value;
 }
 for(unsigned j=0;j<16;++j)if(ring[j]!=12345.0f||ring[count+16+j]!=-12345.0f)throw std::runtime_error("Ring canary changed");
 canonical(s.value,readers.value);write(out,blocks);write(out,s.value);write(out,a.value);write(out,readers.value);
 out.write(reinterpret_cast<const char*>(ring.data()+16),count*4);for(const auto&x:audio)write(out,x);
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cout<<"cases="<<cases<<" state/arena/readers/ring/audio canaries=unchanged\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
