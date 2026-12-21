#include "RecoveredReverbProcessing.hpp"
#include "RecoveredLatePreparation.hpp"
#include "../RecoveredEarlyReflections.hpp"
#include "../tape/RecoveredTapePrimitives.hpp"
#include "../../RecoveredFilterCoefficients.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <stdexcept>
#include <vector>
#include <csignal>
#include <cstdio>
#include <sys/ucontext.h>
#ifdef LATE_REFERENCE_X86
#include "../../ReviewedPeImage.hpp"
#include "../../amps/AmpFarLiteralReference.hpp"
#endif
using namespace reloaded::dsp;using namespace reloaded::dsp::timefx;using namespace reloaded::dsp::timefx::late;
namespace {
template<class T>T& at(std::uint8_t* p,unsigned o){return *reinterpret_cast<T*>(p+o);}
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary");}};
#ifdef LATE_REFERENCE_X86
volatile unsigned currentCase=0,currentBlock=0;
void diagnostic(int sig,siginfo_t* info,void* context){auto* c=reinterpret_cast<ucontext_t*>(context);std::fprintf(stderr,"signal=%d case=%u block=%u rip=%llx fault=%p\n",sig,currentCase,currentBlock,static_cast<unsigned long long>(c->uc_mcontext->__ss.__rip),info->si_addr);_Exit(128+sig);}
#endif
void canonical(ReverbProcessingState& s){auto* p=s.bytes.data();for(auto& r:at<LateNetworkAState>(p,0xad0).rings)r.samples=nullptr;for(auto& r:at<LateNetworkBState>(p,0x34070).rings)r.samples=nullptr;}
void filterFixture(LateFilter& f,unsigned n){f={48000,1000,.707f,1,0,1,{.3f,.1f,.03f,-.4f,.1f},{float(n%3)*.001f,float(n%7)*-.001f,123,-456}};}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);const std::array<char,8> magic{'N','D','S','P','R','V','P','1'};write(out,magic);const std::uint32_t count=40;write(out,count);auto state=std::make_unique<ReverbProcessingState>();
 for(unsigned n=0;n<count;++n){auto& s=*state;s.bytes.fill(0);auto* p=s.bytes.data();const float rate=std::array<float,4>{22050,44100,48000,96000}[n%4];
  initializeLateNetworkA(at<LateNetworkAStorage>(p,0xad0));initializeLateNetworkB(at<LateNetworkBStorage>(p,0x34070));
  auto gain=[&](unsigned o,float current,float target,float remaining){at<LateSourceGain20>(p,o)={rate,10,current,target,remaining};};
  auto* a=p+0x690;for(unsigned base:{0x80u,0x140u,0x200u})for(unsigned j=0;j<2;++j)filterFixture(at<LateFilter>(a,base+j*60),n+j);
  for(unsigned o:{0xf8u,0x1b8u,0x278u})at<float>(a,o)=1;
  gain(0x690+0x332ac,0,0,0);gain(0x690+0x332c0,1,1,0);
  auto* b=p+0x33f30;for(unsigned base:{0x2d178u,0x2d238u})for(unsigned j=0;j<2;++j)filterFixture(at<LateFilter>(b,base+j*60),n+j);
  at<float>(b,0x2d1f0)=1;at<float>(b,0x2d2b0)=1;
  gain(0x450+0x60d9c,0,0,0);gain(0x450+0x60db0,1,1,0);
  const unsigned mode=(n/4)%2;at<unsigned>(p,0x450+0x611fc)=mode;at<unsigned>(p,0x450+0x611f8)=mode;
  gain(0x450+0x611d0,mode==0?1:0,mode==0?1:0,0);gain(0x450+0x611e4,mode==1?1:0,mode==1?1:0,0);
  at<unsigned>(p,0x450+0x6120c)=n%2;at<unsigned>(p,0x450+0x61208)=n%4*16;
  if(!resetEarlyReflections(at<EarlyReflectionsState>(p,0x61ea0),rate,float(n%5)*25))throw std::runtime_error("Early fixture");
  gain(0x61a6c,.2f,.2f,0);gain(0x61a80,.8f,.8f,0);
  for(unsigned o:{0x40u,0x228u})tape::prepareTapeStereoBand(at<tape::TapeStereoBand>(p,o),rate,RecoveredFilterType::lowpassSecond,std::min(4000.0f,rate*.4f),.707f,1);
  gain(0x923f4,0,0,0);gain(0x92408,1,1,0);gain(0x92420,.8f,.8f,0);gain(0x92434,.4f,.4f,0);
  at<unsigned>(p,0x92448)=n%4*16;at<unsigned>(p,0x61a94)=(n+1)%4*16;at<unsigned>(a,0x332d4)=(n+2)%4*16;at<unsigned>(p,0x450+0x60dc4)=(n+3)%4*16;
  // Some fixtures begin a native mode handoff. Source processing itself
  // finishes the fade, resets the previous algorithm and activates the next.
  if(n%5==4){at<unsigned>(p,0x450+0x611f8)=1-mode;gain(0x450+(mode?0x611e4:0x611d0),1,0,64);at<unsigned>(p,0x450+0x61200)=1;}
  const std::uint32_t blocks=n>=32?2048:4;canonical(s);write(out,blocks);write(out,s);
  for(unsigned block=0;block<blocks;++block){std::array<float,64> audio;for(unsigned i=0;i<32;++i){const unsigned t=block*32+i;const float x=n%4==0?(t==0?1:0):(n%4==1?.05f:(n%4==2?float(.15*std::sin(t*.171)):float(.1*std::sin(t*.731)+.04*std::sin(t*.031))));audio[i]=x;audio[32+i]=(n%3==0?-1.0f:.7f)*x;}write(out,audio);}
 }
}
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}if(argc!=4)throw std::runtime_error("Usage PE cases output");
#ifdef LATE_REFERENCE_X86
 struct sigaction action{};action.sa_sigaction=diagnostic;action.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
 const reloaded::oracle::Region regions[]{
#include "LateProcessingRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);using Function=void(__attribute__((ms_abi))*)(void*,float**);
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','R','V','P','1'})throw std::runtime_error("Magic");std::uint32_t count;read(in,count);if(count>128)throw std::runtime_error("Count");write(out,magic);write(out,count);auto state=std::make_unique<Guarded<ReverbProcessingState>>();
 for(unsigned n=0;n<count;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>4096)throw std::runtime_error("Blocks");read(in,state->value);bindReverbProcessingStorage(state->value);std::vector<std::array<float,64>> results(blocks);
  for(unsigned block=0;block<blocks;++block){Guarded<std::array<float,64>> audio;read(in,audio.value);
#ifdef LATE_REFERENCE_X86
   currentCase=n;currentBlock=block;float* channels[]{audio.value.data(),audio.value.data()+32};
#ifdef LATE_SUB_B
   reinterpret_cast<Function>(0x14058e790)(state->value.bytes.data()+0x33f30,channels);
#else
   reinterpret_cast<Function>(0x14058dfe0)(&state->value,channels);
#endif
#else
#ifdef LATE_SUB_B
   processReverbAlgorithmBBlock32(audio.value.data(),audio.value.data()+32,state->value.bytes.data()+0x33f30);
#else
   processRecoveredReverbBlock32(audio.value.data(),audio.value.data()+32,state->value);
#endif
#endif
   audio.check();state->check();results[block]=audio.value;
  }canonical(state->value);write(out,blocks);write(out,state->value);for(const auto& a:results)write(out,a);
 }if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<count<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
