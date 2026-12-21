#include "RecoveredGuiTap.hpp"
#include "RecoveredTapMath.hpp"
#include "RecoveredTapSquare.hpp"
#include <algorithm>
#include <cmath>
#include <csignal>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <sys/ucontext.h>
#ifdef TAP_REFERENCE_X86
#include "../../../ReviewedPeImage.hpp"
extern "C" void guiTapOriginalNumerical(void*,std::int64_t,std::int64_t,std::uint64_t);
extern "C" void guiTapOriginalNumericalReturn();
extern "C" float guiTapOriginalBpm(void*);
extern "C" void guiTapOriginalBpmReturn();
extern "C" bool guiTapOriginalHasEstimate(void*);
extern "C" void guiTapOriginalHasEstimateReturn();
#endif
using namespace reloaded::dsp::timefx::tape::tap;
namespace {
template<class T>void write(std::ostream& f,const T& value){f.write(reinterpret_cast<const char*>(&value),sizeof(value));if(!f)throw std::runtime_error("Write");}
template<class T>struct Guarded {std::array<unsigned char,64> before;alignas(32)T value;std::array<unsigned char,64> after;Guarded(){before.fill(0xa5);after.fill(0x5a);std::memset(&value,0,sizeof(value));}void check()const {if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary");}};
struct NativeGui {float minimum=40,maximum=240;std::int64_t *timestamps,*end,*capacity;float *weights,*weightsEnd,*weightsCapacity;std::uint64_t count;float interval,variance;};static_assert(sizeof(NativeGui)==72);
void bind(NativeGui& a,TapEstimatorState& s){a={40,240,s.timestamps.data(),s.timestamps.data()+s.count,s.timestamps.data()+8,s.weights.data(),s.weights.data()+s.count,s.weights.data()+8,s.count,s.intervalMilliseconds,s.variance};}
void capture(TapEstimatorState& s,const NativeGui& a){s.count=a.count;s.intervalMilliseconds=a.interval;s.variance=a.variance;if(a.end!=a.timestamps+a.count||a.weightsEnd!=a.weights+a.count)throw std::runtime_error("Vector invariant");}
std::int64_t delta(std::int64_t a,std::int64_t b){const auto u=std::uint64_t(a)-std::uint64_t(b);std::int64_t result;std::memcpy(&result,&u,8);return result;}
unsigned currentCase=0,currentEvent=0;
std::uint32_t random(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
#ifdef TAP_REFERENCE_X86
void fault(int signal,siginfo_t* info,void* context){auto*c=static_cast<ucontext_t*>(context);std::cerr<<"fault signal="<<signal<<" case="<<currentCase<<" event="<<currentEvent<<" rip="<<std::hex<<c->uc_mcontext->__ss.__rip<<" address="<<info->si_addr<<std::dec<<'\n';std::_Exit(128+signal);}
void jump(std::uintptr_t address,std::uintptr_t target){const auto page=address&~std::uintptr_t(4095);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_WRITE))throw std::runtime_error("Bridge RW");const std::uint8_t prefix[]{0x48,0xb8};std::memcpy(reinterpret_cast<void*>(address),prefix,2);std::memcpy(reinterpret_cast<void*>(address+2),&target,8);const std::uint8_t end[]{0xff,0xe0};std::memcpy(reinterpret_cast<void*>(address+10),end,2);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_EXEC))throw std::runtime_error("Bridge RX");}
void predicateReturn(std::uintptr_t target){constexpr std::uintptr_t address=0x141af8cb0,page=address&~std::uintptr_t(4095);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_WRITE))throw std::runtime_error("Predicate bridge RW");const std::uint8_t prefix[]{0x49,0xbb};std::memcpy(reinterpret_cast<void*>(address),prefix,2);std::memcpy(reinterpret_cast<void*>(address+2),&target,8);const std::uint8_t end[]{0x41,0xff,0xe3};std::memcpy(reinterpret_cast<void*>(address+10),end,3);if(mprotect(reinterpret_cast<void*>(page),4096,PROT_READ|PROT_EXEC))throw std::runtime_error("Predicate bridge RX");}
using Exp=float(__attribute__((ms_abi))*)(float);
#endif
bool safeNext(const TapEstimatorState& s,std::int64_t duration){
 if(s.count<2)return true;
 const float difference=float(duration)-s.intervalMilliseconds;
 if(!(difference==0.f||(std::isfinite(difference)&&std::fabs(difference)>=0x1p-20f&&std::fabs(difference)<=2000.f)))return false;
 return tapExpWithinNumericDomain((tapSquare(difference)*-.5f)/s.variance);
}
}
int main(int argc,char**argv){try{if(argc!=3&&argc!=4)throw std::runtime_error("Usage: gui-reference PE output [salt]");const auto salt=argc==4?unsigned(std::stoul(argv[3])):0;
#ifdef TAP_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
#include "GuiTapRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));jump(0x141afa431,reinterpret_cast<std::uintptr_t>(&guiTapOriginalNumericalReturn));jump(0x141af686e,0x141af6e62);jump(0x141af6e7b,reinterpret_cast<std::uintptr_t>(&guiTapOriginalBpmReturn));predicateReturn(reinterpret_cast<std::uintptr_t>(&guiTapOriginalHasEstimateReturn));struct sigaction sa{};sa.sa_sigaction=fault;sa.sa_flags=SA_SIGINFO;sigaction(SIGBUS,&sa,nullptr);sigaction(SIGSEGV,&sa,nullptr);sigaction(SIGILL,&sa,nullptr);
#endif
 std::ofstream out(argv[2],std::ios::binary);write(out,std::array<char,8>{'G','U','I','T','A','P','0','1'});write(out,salt);
 const unsigned expCases=salt?750000:250000;write(out,expCases);std::uint32_t seed=0x54a7312u+salt;
 for(unsigned i=0;i<expCases;++i){const float x=i<1000?std::nextafter(-103.97207708399179f,0.f)+float(i)*.000001f:-103.97206f+float(random(seed)%103972061u)*.000001f;if(!tapExpWithinNumericDomain(x))throw std::runtime_error("Exp fixture domain");
#ifdef TAP_REFERENCE_X86
  const float result=reinterpret_cast<Exp>(0x142193990)(x);
#else
  const float result=tapExp(x);
#endif
  write(out,x);write(out,result);
 }
 const unsigned getterCases=16384;write(out,getterCases);
 for(unsigned i=0;i<getterCases;++i){Guarded<NativeGui> accessor;auto& a=accessor.value;
  a.minimum=std::array<float,4>{40,60,120,40}[i%4];a.maximum=std::array<float,4>{240,180,120,300}[i%4];
  a.interval=i<8?std::array<float,8>{-1.f,0.f,-0.f,10.f,250.f,1500.f,INFINITY,NAN}[i]:.1f+float(random(seed)%40000000u)*.0001f;
  write(out,a.minimum);write(out,a.maximum);write(out,a.interval);
#ifdef TAP_REFERENCE_X86
  const bool valid=guiTapOriginalHasEstimate(&a);write(out,valid);if(valid)write(out,guiTapOriginalBpm(&a));
#else
  const bool valid=guiTapHasEstimate(a.interval);write(out,valid);if(valid)write(out,guiTapBeatsPerMinute(a.interval,a.minimum,a.maximum));
#endif
  accessor.check();
 }
 const unsigned cases=salt?2048:512;write(out,cases);unsigned calls=0,exclusions=0,historyResets=0;
 for(unsigned n=0;n<cases;++n){currentCase=n;Guarded<TapEstimatorState> guarded;auto& state=guarded.value;Guarded<NativeGui> native;std::int64_t now=1700000000000ll+n;seed=0x7849abdu+n*23747+salt;const unsigned events=96;write(out,events);
  for(unsigned j=0;j<events;++j){currentEvent=j;std::int64_t duration;
   const auto style=n%8;
   if(style==0)duration=std::array<std::int64_t,8>{10,20,250,500,750,1000,1500,2000}[(n/8)%8];
   else if(style==1)duration=500+int(random(seed)%9)-4;
   else if(style==2)duration=10+random(seed)%1991;
   else if(style==3)duration=std::array<std::int64_t,8>{10,2000,1000,1001,999,10,1999,20}[j%8];
   else if(style==4)duration=j%7==6?2001:300+int(random(seed)%11)-5;
   else if(style==5)duration=j%13==12?std::array<std::int64_t,4>{0,9,-1,2001}[(j/13)%4]:1000;
   else if(style==6)duration=10+random(seed)%40;
   else duration=std::array<std::int64_t,8>{10,2000,0,-10000,9,2001,1999,250}[j%8];
   now+=duration;
   // Preparation is an independently documented static port of the GUI
   // integer/history blocks. Only the numerical suffix below is executed
   // from original bytes; no opaque GUI prologue or error reporter is mapped.
   if(state.count==8){for(unsigned k=0;k<7;++k){state.timestamps[k]=state.timestamps[k+1];state.weights[k]=state.weights[k+1];}--state.count;}
   const auto elapsed=state.count?delta(now,state.timestamps[state.count-1]):now;bool reset=false;
   if(state.count&&(std::uint64_t(elapsed)-10u)>1990u){resetTapEstimator(state);reset=true;++historyResets;}
   if(!safeNext(state,elapsed)){write(out,false);++exclusions;break;}write(out,true);write(out,reset);write(out,elapsed);
   bool qualified=true;float result;
#ifdef TAP_REFERENCE_X86
   bind(native.value,state);guiTapOriginalNumerical(&native.value,now,elapsed,state.count+1);capture(state,native.value);result=state.intervalMilliseconds;
#else
   result=guiTapNumericalStep(state,now,elapsed,qualified);if(!qualified)throw std::runtime_error("Unexpected domain");
#endif
   write(out,result);write(out,state);
#ifdef TAP_REFERENCE_X86
   const bool valid=guiTapOriginalHasEstimate(&native.value);write(out,valid);if(valid)write(out,guiTapOriginalBpm(&native.value));
#else
   const bool valid=guiTapHasEstimate(result);write(out,valid);if(valid)write(out,guiTapBeatsPerMinute(result,40.f,240.f));
#endif
   ++calls;guarded.check();native.check();if(state.count<1||state.count>8)throw std::runtime_error("Count");
  }
 }
 write(out,calls);write(out,exclusions);write(out,historyResets);std::cerr<<"gui_numeric_calls="<<calls<<" exp_cases="<<expCases<<" excluded_suffix_calls="<<exclusions<<" source_gap_resets="<<historyResets<<" canaries=unchanged\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
