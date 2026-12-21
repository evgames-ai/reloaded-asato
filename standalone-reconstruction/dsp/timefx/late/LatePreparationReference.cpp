#include "RecoveredLatePreparation.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <csignal>
#include <cstdio>
#include <sys/ucontext.h>
#ifdef LATE_REFERENCE_X86
#include "../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::late;
namespace {
#ifdef LATE_REFERENCE_X86
volatile unsigned currentCase=0;
void diagnostic(int sig,siginfo_t* info,void* context){auto* c=reinterpret_cast<ucontext_t*>(context);std::fprintf(stderr,"signal=%d case=%u rip=%llx fault=%p\n",sig,currentCase,static_cast<unsigned long long>(c->uc_mcontext->__ss.__rip),info->si_addr);_Exit(128+sig);}
#endif
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary");}};
template<class T>void canonical(T& state){for(auto& r:state.rings)r.samples=nullptr;}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);const std::array<char,8> magic{'N','D','S','P','L','P','R','1'};write(out,magic);const std::uint32_t count=66;write(out,count);
 auto a=std::make_unique<LateNetworkAStorage>();auto b=std::make_unique<LateNetworkBStorage>();
 for(unsigned n=0;n<count;++n){const std::uint32_t kind=n<2?n:(n%2+2);write(out,kind);
  if(kind==0){a->bytes.fill(0);write(out,*a);}else if(kind==1){b->bytes.fill(0);write(out,*b);}
  else if(kind==2){initializeLateNetworkA(*a);auto& s=lateNetworkAState(*a);s.highGain=.1f+float(n%16)*.1f;s.lowGain=.1f+float(n%13)*.1f;s.highFrequency=20+float(n%16)*120;s.lowFrequency=2000+float(n%13)*1000;s.modulationScale=n;
   for(auto& f:s.filters)for(unsigned j=0;j<4;++j)f.history[j]=float(n+j)*.01f;
   for(auto& ring:s.rings){ring.writeIndex=n%ring.size;std::fill_n(ring.samples,ring.size,.125f);}canonical(s);write(out,*a);}
  else{initializeLateNetworkB(*b);auto& s=lateNetworkBState(*b);s.predelaySeconds=float(n%17)*.0125f;s.activePredelay=1;s.pendingPredelay=1;s.predelayGains[0].current=.2f;s.predelayGains[1].current=.8f;
   for(auto& f:s.filters)for(unsigned j=0;j<4;++j)f.history[j]=float(n+j)*.01f;
   for(auto& ring:s.rings){ring.writeIndex=n%ring.size;std::fill_n(ring.samples,ring.size,-.125f);}canonical(s);write(out,*b);}
 }
}
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}if(argc!=4)throw std::runtime_error("Usage PE corpus output");
#ifdef LATE_REFERENCE_X86
 struct sigaction action{};action.sa_sigaction=diagnostic;action.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
 const reloaded::oracle::Region regions[]{
#include "LatePrepareRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
 using Function=void(__attribute__((ms_abi))*)(void*);
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','L','P','R','1'})throw std::runtime_error("Magic");
 std::uint32_t count;read(in,count);if(count>512)throw std::runtime_error("Count");write(out,magic);write(out,count);
 auto a=std::make_unique<Guarded<LateNetworkAStorage>>();auto b=std::make_unique<Guarded<LateNetworkBStorage>>();
 for(unsigned n=0;n<count;++n){
#ifdef LATE_REFERENCE_X86
  currentCase=n;
#endif
  std::uint32_t kind;read(in,kind);if(kind>3)throw std::runtime_error("Kind");write(out,kind);
  if(kind%2==0){read(in,a->value);if(kind==2)bindLateNetworkAStorage(a->value);
#ifdef LATE_REFERENCE_X86
   reinterpret_cast<Function>(kind==0?0x140625be0:0x140625e90)(&a->value);
#else
   if(kind==0)initializeLateNetworkA(a->value);else resetLateNetworkA(lateNetworkAState(a->value));
#endif
   a->check();canonical(lateNetworkAState(a->value));write(out,a->value);
  }else{read(in,b->value);if(kind==3)bindLateNetworkBStorage(b->value);
#ifdef LATE_REFERENCE_X86
   reinterpret_cast<Function>(kind==1?0x142189dc0:0x142189b70)(&b->value);
#else
   if(kind==1)initializeLateNetworkB(b->value);else resetLateNetworkB(lateNetworkBState(b->value));
#endif
   b->check();canonical(lateNetworkBState(b->value));write(out,b->value);
  }
 }if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<count<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
