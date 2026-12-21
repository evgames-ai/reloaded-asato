#include "RecoveredDoubler.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <vector>
#ifdef DOUBLER_REFERENCE_X86
#include "../ReviewedPeImage.hpp"
#include "../amps/AmpFarLiteralReference.hpp"
#include <xmmintrin.h>
extern "C" void invokeDoublerPrepare(void*,const float*);
extern "C" void doublerPrepareContinuation();
#endif
using namespace reloaded::dsp::doubler;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failure");}
template<class T>struct Guarded {
 std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
 explicit Guarded(unsigned fill=0){before.fill(0xa5);after.fill(0x5a);std::memset(&value,fill,sizeof(value));}
 void check()const{if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}
};
std::uint32_t word(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
void fixtures(const char* path,unsigned salt=0){std::ofstream out(path,std::ios::binary);write(out,std::array<char,8>{'D','O','U','B','F','U','L','1'});const unsigned cases=72;write(out,cases);
 for(unsigned n=0;n<cases;++n){const unsigned kind=n<8?0:n<24?1:n<40?2:3,blocks=kind<2?0:(salt?4096:(n%4==0?4096:32)),fill=n%2?0xa5:0;
  const float rate=kind==1?std::array<float,4>{22050,44100,48000,96000}[n%4]:48000;
  const std::array<float,4> targets{kind<2?float(n%2):1.0f,std::array<float,8>{3,6,10,20,27,40,50,60}[n%8],kind<2?float(int(n%5)*10-40):0.0f,kind<2?float(int(n%5)*10-28):1.3f};
  write(out,kind);write(out,blocks);write(out,fill);write(out,rate);write(out,targets);
  std::uint32_t seed=328947+n+salt;for(unsigned b=0;b<blocks;++b){std::array<float,4> event=targets;if(b%127==0){event[0]=float((b/127+n)%3!=0);event[1]=salt?3.0f+float(word(seed)%57001)*.001f:std::array<float,8>{3,6,10,20,27,40,50,60}[(b/127+n)%8];event[2]=salt?-40.0f+float(word(seed)%52001)*.001f:std::array<float,4>{0,-6,-40,3}[(b/127+n)%4];event[3]=salt?-40.0f+float(word(seed)%52001)*.001f:std::array<float,4>{1.3f,-3,-40,6}[(b/127+n)%4];}write(out,event);
   std::array<float,64> audio;for(unsigned i=0;i<32;++i){const unsigned t=b*32+i;float x;
    switch(n%8){case 0:x=t%2048==0?.7f:0;break;case 1:x=t%3072<64?.3f:0;break;case 2:x=float(.3*std::sin(t*.0123));break;case 3:x=float(.1*std::sin(t*.731)+.2*std::sin(t*.091));break;case 4:x=float(int(word(seed)%20001)-10000)*.00003f;break;case 5:x=((t/1024)%2)?0.0f:.1f;break;case 6:x=t%2?.2f:-.2f;break;default:x=0.0f;}
    if(salt){const float envelope=t%1739<339?1.0f:.001f;x*=envelope;}
    audio[i]=x;audio[32+i]=n%3==0?float(.2*std::sin(t*(.013+.0017*(salt%157))))*(salt?(t%1223<270?1.0f:.001f):1.0f):(n%3==1?x:.7f*x);
   }write(out,audio);
  }
 }
}
void canonical(DoublerSourceState& s,DoublerStorage& storage){
 s.core.adaptive=nullptr;s.core.ring=nullptr;s.core.crossings=nullptr;s.core.periods=nullptr;
 storage.adaptive.samples=nullptr;storage.adaptive.crossingOffsets=nullptr;storage.adaptive.periods=nullptr;
 for(auto& p:s.parameters)p.owner=0;
}
#ifdef DOUBLER_REFERENCE_X86
struct Allocation {void* pointer;std::size_t size;};
std::array<Allocation,4> allocations;unsigned allocationIndex=0;
void* __attribute__((ms_abi)) privateAllocate(std::size_t size){if(allocationIndex>=4||allocations[allocationIndex].size!=size)std::abort();return allocations[allocationIndex++].pointer;}
void jump(std::uintptr_t address,std::uintptr_t target){const auto page=address&~std::uintptr_t(4095);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_WRITE))throw std::runtime_error("Bridge protect");const std::uint8_t prefix[]{0x48,0xb8};std::memcpy(reinterpret_cast<void*>(address),prefix,2);std::memcpy(reinterpret_cast<void*>(address+2),&target,8);const std::uint8_t end[]{0xff,0xe0};std::memcpy(reinterpret_cast<void*>(address+10),end,2);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_EXEC))throw std::runtime_error("Bridge RX");}
using Init=void(__attribute__((ms_abi))*)(void*);
using Callback=void(__attribute__((ms_abi))*)(void*,float);
using Setter=void(__attribute__((ms_abi))*)(void*,float);
using Process=void(__attribute__((ms_abi))*)(void*,float**);
#endif
}
int main(int argc,char** argv){try{
 if((argc==3||argc==4)&&std::string(argv[1])=="--fixtures"){fixtures(argv[2],argc==4?static_cast<unsigned>(std::stoul(argv[3])):0);return 0;}
 if(argc!=4)throw std::runtime_error("Usage: reference PE input output");
#ifdef DOUBLER_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
#include "DoublerCompleteRegions.inc"
 };
 reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);
 jump(0x1415fbbfc,reinterpret_cast<std::uintptr_t>(&privateAllocate));jump(0x1415fbf58,reinterpret_cast<std::uintptr_t>(&privateAllocate));
 jump(0x140600a01,reinterpret_cast<std::uintptr_t>(&doublerPrepareContinuation));
 std::cerr<<"MXCSR="<<_mm_getcsr()<<" original numeric constructor plus4 bounded arena allocations; prepare slice497bytes plus12byte return continuation\n";
#else
 std::uint64_t fpcr;__asm__ volatile("mrs %0, fpcr":"=r"(fpcr));std::cerr<<"FPCR="<<fpcr<<'\n';
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'D','O','U','B','F','U','L','1'})throw std::runtime_error("Magic");unsigned cases;read(in,cases);if(cases!=72)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);unsigned triggers=0;
 for(unsigned n=0;n<cases;++n){unsigned kind,blocks,fill;float rate;std::array<float,4> targets;read(in,kind);read(in,blocks);read(in,fill);read(in,rate);read(in,targets);if(kind>4||blocks>4096||(fill!=0&&fill!=0xa5)||rate<22050||rate>96000)throw std::runtime_error("Case bounds");Guarded<DoublerSourceState> state(fill);Guarded<DoublerStorage> storage(fill);auto& s=state.value;auto& v=storage.value;
#ifdef DOUBLER_REFERENCE_X86
  allocations={Allocation{&v.adaptive,0x80},Allocation{v.ring.data(),0x3200},Allocation{v.crossings.data(),100},Allocation{v.periods.data(),400}};allocationIndex=0;
  reinterpret_cast<Init>(0x140600e50)(&s);if(allocationIndex!=4)throw std::runtime_error("Arena use");
#else
  initialiseDoublerSource(s,v);
#endif
  if(kind>0){for(unsigned i=0;i<4;++i){auto& p=s.parameters[i];if(p.target!=targets[i]){
#ifdef DOUBLER_REFERENCE_X86
    reinterpret_cast<Setter>(0x14057a640)(&p,targets[i]);
#else
    setDoublerControlTarget(p,targets[i]);
#endif
  }}
#ifdef DOUBLER_REFERENCE_X86
   invokeDoublerPrepare(&s,&rate);
#else
   prepareDoublerSource(s,rate);
#endif
  }
  std::ostringstream result(std::ios::binary);write(result,kind);write(result,blocks);
  // Constructor/preparation complete states are recorded before processing.
  {auto a=s;auto b=v;canonical(a,b);write(result,a);write(result,b);}
  for(unsigned b=0;b<blocks;++b){std::array<float,4> event;Guarded<std::array<float,64>> audio;read(in,event);read(in,audio.value);
   if(b%127==0){for(unsigned i=0;i<4;++i){auto& p=s.parameters[i];if(p.target!=event[i]){
#ifdef DOUBLER_REFERENCE_X86
     reinterpret_cast<Setter>(0x14057a640)(&p,event[i]);
#else
     setDoublerControlTarget(p,event[i]);
#endif
   }}}
   if(kind==4&&b%1021==1020){
#ifdef DOUBLER_REFERENCE_X86
    invokeDoublerPrepare(&s,&rate);
#else
    prepareDoublerSource(s,rate);
#endif
   }
   // The source constructor leaves all four generic parameter ramps at0.
   // This harness schedules their immediate callbacks at block boundaries;
   // it is deliberately not a claim about the full host/JIT dispatcher.
   for(unsigned i=0;i<4;++i){auto& p=s.parameters[i];if((p.flags&255u)!=0){
#ifdef DOUBLER_REFERENCE_X86
     if(p.blocks||p.remaining)throw std::runtime_error("Unexpected generic ramp");p.current=p.target;p.flags&=~255u;p.remaining=0;
     reinterpret_cast<Callback>(p.callback)(&s,p.current);
#else
     if(advanceDoublerControl(p))applyDoublerSourceCallback(s,i,p.current);
#endif
   }}
   const auto rngBefore=s.core.delayRandom.random.i;
#ifdef DOUBLER_REFERENCE_X86
   float* channels[]{audio.value.data(),audio.value.data()+32};reinterpret_cast<Process>(kind==2?0x14218b7d0:0x140600130)(kind==2?static_cast<void*>(&s.core):static_cast<void*>(&s),channels);
#else
   if(kind==2)processDoublerCoreBlock32(audio.value.data(),audio.value.data()+32,s.core);else processDoublerSourceBlock32(audio.value.data(),audio.value.data()+32,s);
#endif
   triggers+=rngBefore!=s.core.delayRandom.random.i;write(result,audio.value);state.check();storage.check();audio.check();
   if(s.core.adaptive->writeIndex<0||s.core.adaptive->writeIndex>=3200||s.core.adaptive->writeIndex%32)throw std::runtime_error("Ring cursor");
  }
  canonical(s,v);write(result,s);write(result,v);state.check();storage.check();
  const auto payload=result.str();const unsigned size=payload.size();write(out,size);out.write(payload.data(),size);
 }
 if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<cases<<" triggers="<<triggers<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
