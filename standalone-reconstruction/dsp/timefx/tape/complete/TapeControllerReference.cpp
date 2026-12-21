// Complete outer entry61db40; fixtures do not establish prepare equivalence.
#include "TapeControllerReferenceSupport.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#include <csignal>
#include <cstdio>
#include <sys/ucontext.h>
#ifdef TAPE_CONTROLLER_X86
#include "../../../ReviewedPeImage.hpp"
#include "../../../amps/AmpFarLiteralReference.hpp"
#endif
using namespace reloaded::dsp::timefx::tape;
namespace {
#if defined(TAPE_CONTROLLER_X86)
volatile unsigned currentCase=0,currentBlock=0;
void diagnostic(int sig,siginfo_t*info,void*context){
 const auto*c=reinterpret_cast<ucontext_t*>(context);
 std::fprintf(stderr,"signal=%d case=%u block=%u rip=%llx fault=%p\n",sig,currentCase,currentBlock,
  static_cast<unsigned long long>(c->uc_mcontext->__ss.__rip),info->si_addr);
 _Exit(128+sig);
}
#endif
template<class T>void read(std::istream&f,T&v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Input truncated");}
template<class T>void write(std::ostream&f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failed");}
template<class T>struct Guarded {std::array<std::uint8_t,64>before;alignas(32)T value;std::array<std::uint8_t,64>after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
using Readers=std::array<TapeFractionalReader,4>;
void canonicalCore(TapeCoreState&s,Readers&r){s.saturation.arenaVector.fill(nullptr);s.saturation.weights.fill(nullptr);s.saturation.biases=nullptr;s.saturation.states.fill(nullptr);
 s.modulation.model.wowTable=s.modulation.model.flutterTable=nullptr;s.modulation.ring=nullptr;s.ring.samples=nullptr;s.readers.fill(nullptr);for(auto& x:r)x.ring=nullptr;}
void bindCore(TapeCoreState&s,TapeSaturationArena&a,Readers&r,float*ring){bindTapeSaturationStorage(s.saturation,a);bindTapeWowFlutterStorage(s.modulation);s.ring.samples=ring;for(unsigned j=0;j<4;++j){s.readers[j]=&r[j];r[j].ring=&s.ring;}}
void canonical(TapeDelayObject&s,Readers&r){canonicalCore(s.dsp.core,r);tape_reference::callbacks(s,false);}
void bind(TapeDelayObject&s,TapeSaturationArena&a,Readers&r,float*ring){bindCore(s.dsp.core,a,r,ring);tape_reference::callbacks(s,true);}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);std::array<char,8>magic{'N','D','S','P','T','C','T','1'};write(out,magic);std::uint32_t count=80;write(out,count);
 for(unsigned n=0;n<count;++n){RecoveredTapeDelay effect;const float rate=std::array<float,4>{22050,44100,48000,96000}[n%4];
 TapeDelaySettings settings;settings.active=true;settings.mode=(n/4)%4;settings.syncMode=n%3;settings.timeMilliseconds=std::array<float,6>{16,32,80,250,500,2500}[n%6];settings.width=float(n%5)*.25f;settings.treble=float((n/5)%5)*.25f;settings.bass=float((n/7)%5)*.25f;settings.tapeModulation=float(n%5)*.25f;settings.tapeDrive=float((n/3)%5)*.25f;
 if(!effect.prepare(rate,settings))throw std::runtime_error("Fixture prepare failed");
 auto state=effect.state();auto arena=effect.saturationArena();Readers readers;for(unsigned j=0;j<4;++j)readers[j]=*state.dsp.core.readers[j];
 std::vector<float>ring(state.dsp.core.ring.samples,state.dsp.core.ring.samples+state.dsp.core.ring.size);
 const bool stream=n>=64;std::uint32_t blocks=stream?4096:4;
 if(!stream){state.dsp.core.ring.writeIndex=std::array<int,4>{0,1,state.dsp.core.ring.size-32,state.dsp.core.ring.size-1}[n%4];for(unsigned j=0;j<ring.size();++j)ring[j]=float(std::sin(double(j+n)*.731)*.1);}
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
#ifdef TAPE_CONTROLLER_X86
struct sigaction action{};action.sa_sigaction=diagnostic;action.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
#endif
if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}
if(argc!=4)throw std::runtime_error("Expected PE cases output");
#ifdef TAPE_CONTROLLER_X86
const reloaded::oracle::Region regions[]{
#include "CoreReferenceRegions.inc"
#include "ControllerReferenceRegions.inc"
 {0x14061db40,762,true},{0x14058f2c0,133,true},{0x14057ca80,1047,true},
 {0x142178380,192,true},{0x1421785d0,174,true},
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
if(magic!=std::array<char,8>{'N','D','S','P','T','C','T','1'})throw std::runtime_error("Magic");
std::uint32_t cases;read(in,cases);if(cases>512)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);
for(unsigned n=0;n<cases;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>8192)throw std::runtime_error("Block bound");
 Guarded<TapeDelayObject>s;Guarded<TapeSaturationArena>a;Guarded<Readers>readers;read(in,s.value);read(in,a.value);read(in,readers.value);
 const auto count=s.value.dsp.core.ring.size;if(count<2048||count>240032||s.value.dsp.core.ring.writeIndex<0||s.value.dsp.core.ring.writeIndex>=count)throw std::runtime_error("Ring bounds");
 std::vector<float>ring(count+32);std::fill_n(ring.data(),16,12345.0f);std::fill_n(ring.data()+16+count,16,-12345.0f);in.read(reinterpret_cast<char*>(ring.data()+16),count*4);if(!in)throw std::runtime_error("Ring truncated");
 bind(s.value,a.value,readers.value,ring.data()+16);
#ifdef TAPE_CONTROLLER_X86
 s.value.dsp.core.modulation.model.wowTable=reinterpret_cast<const float*>(0x145c65810ull);s.value.dsp.core.modulation.model.flutterTable=reinterpret_cast<const float*>(0x145c6f150ull);
#endif
 std::vector<std::array<float,64>>audio(blocks);
 for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,64>>x;read(in,x.value);
#ifdef TAPE_CONTROLLER_X86
 currentCase=n;currentBlock=b;
#endif
 // Source host's14-parameter loop uses this common64-byte ramp. Inner ramp
 // advancement is independently exercised in the unmodified native scheduler.
 if(b%127==0){const unsigned index=std::array<unsigned,8>{6,7,8,9,10,11,2,13}[(b/127+n)%8];const float value=index==2?float((b/127)%4):float((b/127+n)%5)*.25f;
 auto* p=reinterpret_cast<std::uint8_t*>(&s.value)+index*64;
#ifdef TAPE_CONTROLLER_X86
 using Setter=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<Setter>(0x14057a640)(p,value);
#else
 TapeControlParameter parameter;std::memcpy(&parameter,p,64);setTapeControlTarget(parameter,value);std::memcpy(p,&parameter,64);
#endif
 }
 for(unsigned index=0;index<14;++index){if(index==12)continue;auto* p=reinterpret_cast<std::uint8_t*>(&s.value)+index*64;TapeControlParameter parameter;std::memcpy(&parameter,p,64);
 if(advanceTapeControl(parameter)){std::memcpy(p,&parameter,64);
#ifdef TAPE_CONTROLLER_X86
 using Callback=void(__attribute__((ms_abi)) *)(void*,float);reinterpret_cast<Callback>(parameter.callback)(reinterpret_cast<void*>(parameter.owner),parameter.current);
#else
 applyRecoveredTapeControllerCallback(&s.value,index,parameter.current);
#endif
 }}
#ifdef TAPE_CONTROLLER_X86
 using Update=void(__attribute__((ms_abi)) *)(void*,bool);reinterpret_cast<Update>(0x14061c9f0)(&s.value,false);
#else
 updateRecoveredTapeController(s.value);
#endif
 reinterpret_cast<std::uint8_t*>(&s.value)[0x31a8]=0;

#ifdef TAPE_CONTROLLER_X86
 float* channels[]{x.value.data(),x.value.data()+32};reinterpret_cast<Kernel>(0x14061db40)(&s.value.dsp,channels);
#else
 processTapeDelayBlock32(x.value.data(),x.value.data()+32,s.value.dsp,a.value);
#endif
 s.check();a.check();readers.check();x.check();audio[b]=x.value;
 }
 for(unsigned j=0;j<16;++j)if(ring[j]!=12345.0f||ring[count+16+j]!=-12345.0f)throw std::runtime_error("Ring canary changed");
 canonical(s.value,readers.value);write(out,blocks);write(out,s.value);write(out,a.value);write(out,readers.value);
 out.write(reinterpret_cast<const char*>(ring.data()+16),count*4);for(const auto&x:audio)write(out,x);
}if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cout<<"cases="<<cases<<" state/arena/readers/ring/audio canaries=unchanged\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
