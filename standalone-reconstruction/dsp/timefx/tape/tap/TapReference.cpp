#include "RecoveredTapEstimator.hpp"
#include "RecoveredTapSquare.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <csignal>
#include <sys/ucontext.h>
#ifdef TAP_REFERENCE_X86
#include "../../../ReviewedPeImage.hpp"
#include "../../../amps/AmpFarLiteralReference.hpp"
#endif
using namespace reloaded::dsp::timefx::tape::tap;
namespace {
template<class T>void write(std::ostream& f,const T&v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write");}
template<class T>struct Guarded {std::array<unsigned char,64> before;alignas(32)T value;std::array<unsigned char,64> after;Guarded(){before.fill(0xa5);after.fill(0x5a);std::memset(&value,0,sizeof(value));}void check()const{if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary");}};
struct NativeTapState {std::int64_t *timestamps,*end,*capacity;float *weights,*weightsEnd,*weightsCapacity;std::uint64_t count;float interval,variance;};static_assert(sizeof(NativeTapState)==64);
void bind(NativeTapState& a,TapEstimatorState& s){a={s.timestamps.data(),s.timestamps.data()+s.count,s.timestamps.data()+8,s.weights.data(),s.weights.data()+s.count,s.weights.data()+8,s.count,s.intervalMilliseconds,s.variance};}
void capture(TapEstimatorState& s,const NativeTapState& a){s.count=a.count;s.intervalMilliseconds=a.interval;s.variance=a.variance;if(a.end!=a.timestamps+a.count||a.weightsEnd!=a.weights+a.count)throw std::runtime_error("Vector length");}
template<class T>void put(void*p,unsigned o,const T&v){std::memcpy(static_cast<unsigned char*>(p)+o,&v,sizeof(v));}
template<class T>T get(const void*p,unsigned o){T v;std::memcpy(&v,static_cast<const unsigned char*>(p)+o,sizeof(v));return v;}
std::int64_t clockValue=0;
unsigned currentCase=0,currentEvent=0;
#ifdef TAP_REFERENCE_X86
void fault(int signal,siginfo_t* info,void* context){auto*c=static_cast<ucontext_t*>(context);std::cerr<<"fault signal="<<signal<<" case="<<currentCase<<" event="<<currentEvent<<" rip="<<std::hex<<c->uc_mcontext->__ss.__rip<<" address="<<info->si_addr<<std::dec<<'\n';std::_Exit(128+signal);}
void clockBridge(){constexpr std::uintptr_t address=0x1415fcfd8,page=address&~std::uintptr_t(4095);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_WRITE))throw std::runtime_error("Clock RW");std::array<unsigned char,14> bytes{0x48,0xb8};const auto pointer=reinterpret_cast<std::uintptr_t>(&clockValue);std::memcpy(bytes.data()+2,&pointer,8);bytes[10]=0x48;bytes[11]=0x8b;bytes[12]=0;bytes[13]=0xc3;std::memcpy(reinterpret_cast<void*>(address),bytes.data(),bytes.size());if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_EXEC))throw std::runtime_error("Clock RX");}
using Estimate=float(__attribute__((ms_abi))*)(void*);
using Reset=void(__attribute__((ms_abi))*)(void*);
using Callback=void(__attribute__((ms_abi))*)(void*);
using Power=float(__attribute__((ms_abi))*)(float,float);
#endif
}
int main(int argc,char**argv){try{if(argc!=3)throw std::runtime_error("Usage: tap-reference PE output");
#ifdef TAP_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
#include "TapRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);clockBridge();struct sigaction sa{};sa.sa_sigaction=fault;sa.sa_flags=SA_SIGINFO;sigaction(SIGBUS,&sa,nullptr);sigaction(SIGSEGV,&sa,nullptr);sigaction(SIGILL,&sa,nullptr);
#endif
 std::ofstream out(argv[2],std::ios::binary);write(out,std::array<char,8>{'T','A','P','O','R','C','0','1'});const unsigned cases=256;write(out,cases);unsigned domainResets=0;
 // Independent square2 sweep covers the CRT operation used by1421836e0.
 const unsigned squares=32769;write(out,squares);for(unsigned i=0;i<squares;++i){const float x=(float(i)-16384.0f)*.1220703125f;
#ifdef TAP_REFERENCE_X86
  const float y=reinterpret_cast<Power>(0x141644c60)(x,2.0f);
#else
  const float y=tapSquare(x);
#endif
  write(out,y);
 }
 for(unsigned n=0;n<cases;++n){currentCase=n;Guarded<TapEstimatorState> state;Guarded<NativeTapState> native;Guarded<std::array<unsigned char,0x31b0>> object;TapeTapControllerState control;control.syncMode=n%3;control.note=n%21;control.freeMilliseconds=500;control.hostTempo=std::array<float,4>{40,80,120,240}[n%4];control.panelTempo=std::array<float,4>{240,120,80,40}[n%4];control.syncedMilliseconds=n%2?500.0f:123.456f;
  const unsigned events=64;write(out,events);std::int64_t now=1700000000000ll+n;bind(native.value,state.value);put(object.value.data(),0x3158,native.value);put(object.value.data(),0x388,control);
  for(unsigned j=0;j<events;++j){currentEvent=j;std::int64_t duration=std::array<std::int64_t,8>{10,20,250,500,750,1000,1500,2000}[n%8];
   if(n%4==1)duration+=static_cast<int>((j+n)%5)-2;
   if(n%4==2&&j%13==12)duration=2001;
   if(n%4==3&&j%11==10)duration=std::array<std::int64_t,5>{0,9,-1,1999,2000}[(j/11)%5];
   // This corpus explicitly starts a fresh history rather than entering the
   // CRT errno/underflow path. That excluded math path is not patched.
   bool reset=false;if(state.value.count>=2&&duration>=10&&duration<=2000){const float d=float(duration)-state.value.intervalMilliseconds;const float exponent=((d*d)*-.5f)/state.value.variance;if(!(exponent>=-100.0f)){reset=true;++domainResets;}}
   if(reset){
#ifdef TAP_REFERENCE_X86
    if(n%2==0)reinterpret_cast<Reset>(0x142183d30)(&native.value);else{auto a=get<NativeTapState>(object.value.data(),0x3158);reinterpret_cast<Reset>(0x142183d30)(&a);put(object.value.data(),0x3158,a);native.value=a;}capture(state.value,native.value);
#else
    resetTapEstimator(state.value);
#endif
   }
   now+=duration;clockValue=now*10000+std::int64_t(j%10000);float estimate=-1;
#ifdef TAP_REFERENCE_X86
   if(n%2==0){estimate=reinterpret_cast<Estimate>(0x1421836e0)(&native.value);capture(state.value,native.value);}
   else{reinterpret_cast<Callback>(0x14061b600)(object.value.data());native.value=get<NativeTapState>(object.value.data(),0x3158);capture(state.value,native.value);control=get<TapeTapControllerState>(object.value.data(),0x388);estimate=state.value.count==1?-1.0f:state.value.intervalMilliseconds;}
#else
   estimate=tapIntervalAt100ns(state.value,clockValue);if(n%2)applyTapeTapInterval(control,estimate);
#endif
   write(out,reset);write(out,estimate);write(out,state.value);write(out,control);state.check();native.check();object.check();
   if(state.value.count<1||state.value.count>8)throw std::runtime_error("Tap count");
  }
 }
 std::cerr<<"cases="<<cases<<" taps="<<cases*64<<" square2="<<squares<<" explicit_domain_resets="<<domainResets<<" canaries=unchanged\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
