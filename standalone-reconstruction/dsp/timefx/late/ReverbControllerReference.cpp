#include "RecoveredReverb.hpp"
#include "RecoveredLatePreparation.hpp"
#include "../tape/RecoveredTapeControls.hpp"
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
#include <xmmintrin.h>
extern "C" void invokeReverbScheduler(void*);
extern "C" void reverbSchedulerContinuation();
#endif
using namespace reloaded::dsp::timefx::late;using reloaded::dsp::timefx::tape::TapeControlParameter;
namespace {
template<class T>T& at(ReverbObject& s,unsigned o){return *reinterpret_cast<T*>(s.bytes.data()+o);}
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check(){if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary");}};
constexpr std::pair<unsigned,unsigned> groups[]{{0,7},{0x62060,2},{0x650,8},{0xad0,7},{0x33f30,6},{0x340f0,5},{0x3e8,5},{0x200,5}};
#ifdef LATE_REFERENCE_X86
volatile unsigned currentCase=0,currentBlock=0;
void diagnostic(int sig,siginfo_t* info,void* context){auto* c=reinterpret_cast<ucontext_t*>(context);std::fprintf(stderr,"signal=%d case=%u block=%u rip=%llx fault=%p\n",sig,currentCase,currentBlock,static_cast<unsigned long long>(c->uc_mcontext->__ss.__rip),info->si_addr);_Exit(128+sig);}
void sourceForce(ReverbObject& s){using Callback=void(__attribute__((ms_abi))*)(void*,float);using Flush=void(__attribute__((ms_abi))*)(void*);
 for(auto [offset,count]:groups){for(unsigned j=0;j<count;++j){auto& p=at<TapeControlParameter>(s,offset+j*64);if(p.callback){p.current=p.target;p.flags&=~255u;p.remaining=0;reinterpret_cast<Callback>(p.callback)(reinterpret_cast<void*>(p.owner),p.current);}}
  if(offset==0x3e8||offset==0x200)reinterpret_cast<Flush>(0x14058f040)(s.bytes.data()+offset);}}
#endif
void owners(ReverbObject& s,bool bind){const auto base=reinterpret_cast<std::uintptr_t>(s.bytes.data());for(auto [offset,count]:groups)for(unsigned j=0;j<count;++j){auto& p=at<TapeControlParameter>(s,offset+j*64);if(p.callback){if(bind){if(p.owner<1||p.owner>s.bytes.size())throw std::runtime_error("Owner bound");p.owner=base+p.owner-1;}else{if(p.owner<base||p.owner>=base+s.bytes.size())throw std::runtime_error("Owner escaped");p.owner=p.owner-base+1;}}}}
void canonical(ReverbObject& s){for(auto& r:at<LateNetworkAState>(s,0xc90).rings)r.samples=nullptr;for(auto& r:at<LateNetworkBState>(s,0x34230).rings)r.samples=nullptr;}
void validateBindings(ReverbObject& s,const ReverbObject& expected){for(auto [offset,count]:groups)for(unsigned j=0;j<count;++j){const unsigned o=offset+j*64;if(std::memcmp(s.bytes.data()+o,expected.bytes.data()+o,0x28)!=0)throw std::runtime_error("Callback/owner/metadata differs from pinned profile");}}
void settingsTargets(ReverbObject& s,unsigned n){const std::array<float,7> values{float((n/4)%2),float(n%5)*.25f,std::array<float,6>{1,2.5f,9,25,45,60}[n%6],20+float(n%5)*120,800+float(n%7)*700,1+float(n%5)*49.75f,0};for(unsigned j=0;j<7;++j)reloaded::dsp::timefx::tape::setTapeControlTarget(at<TapeControlParameter>(s,j*64),values[j]);}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);const std::array<char,8> magic{'N','D','S','P','R','V','C','1'};write(out,magic);const std::uint32_t count=48;write(out,count);auto state=std::make_unique<ReverbObject>();
 for(unsigned n=0;n<count;++n){initializeRecoveredReverbProfile(*state);settingsTargets(*state,n);canonical(*state);const std::uint32_t blocks=n>=32?4096:4;write(out,blocks);write(out,*state);
  for(unsigned block=0;block<blocks;++block){std::array<float,64> audio;for(unsigned i=0;i<32;++i){const unsigned t=block*32+i;const float x=n%4==0?(t==0?1:0):(n%4==1?.05f:(n%4==2?float(.15*std::sin(t*.171)):float(.1*std::sin(t*.731)+.04*std::sin(t*.031))));audio[i]=x;audio[32+i]=(n%3==0?-1.0f:.7f)*x;}write(out,audio);}
 }
}
void automate(ReverbObject& s,unsigned n,unsigned block){if(block%127!=0)return;const unsigned event=block/127;const unsigned index=std::array<unsigned,7>{2,3,4,5,1,0,6}[event%7];
 const std::array<float,7> values{float(event%2),float(event%5)*.25f,1+float(event%10)*6.5f,20+float(event%5)*120,800+float(event%7)*700,1+float(event%5)*49.75f,float(event%2)};const float value=values[index];
#ifdef LATE_REFERENCE_X86
 using Setter=void(__attribute__((ms_abi))*)(void*,float);reinterpret_cast<Setter>(0x14057a640)(&at<TapeControlParameter>(s,index*64),value);
#else
 reloaded::dsp::timefx::tape::setTapeControlTarget(at<TapeControlParameter>(s,index*64),value);
#endif
 (void)n;
}
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}if(argc!=4)throw std::runtime_error("Usage PE cases output");
#ifdef LATE_REFERENCE_X86
 struct sigaction action{};action.sa_sigaction=diagnostic;action.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
 const reloaded::oracle::Region regions[]{
#include "LateControlRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);using Function=void(__attribute__((ms_abi))*)(void*,float**);
 const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));const auto pageStart=0x14213d655ull&~(page-1);if(mprotect(reinterpret_cast<void*>(pageStart),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Continuation RW");
 std::uint8_t continuation[12]{0x48,0xb8,0,0,0,0,0,0,0,0,0xff,0xe0};const auto address=reinterpret_cast<std::uintptr_t>(&reverbSchedulerContinuation);std::memcpy(continuation+2,&address,8);std::memcpy(reinterpret_cast<void*>(0x14213d655),continuation,12);
 if(mprotect(reinterpret_cast<void*>(pageStart),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Continuation RX");
#endif
#ifdef LATE_REFERENCE_X86
 std::cerr<<"initial_mxcsr="<<_mm_getcsr()<<'\n';
#elif defined(__aarch64__)
 std::uint64_t fpcr=0;asm volatile("mrs %0, fpcr":"=r"(fpcr));std::cerr<<"initial_fpcr="<<fpcr<<'\n';
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','R','V','C','1'})throw std::runtime_error("Magic");std::uint32_t count;read(in,count);if(count>128)throw std::runtime_error("Count");write(out,magic);write(out,count);auto state=std::make_unique<Guarded<ReverbObject>>();auto expected=std::make_unique<ReverbObject>();initializeRecoveredReverbProfile(*expected);
 for(unsigned n=0;n<count;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>8192)throw std::runtime_error("Blocks");read(in,state->value);auto& s=state->value;validateBindings(s,*expected);bindReverbProcessingStorage(*reinterpret_cast<ReverbProcessingState*>(s.bytes.data()+0x1c0));
#ifdef LATE_REFERENCE_X86
  currentCase=n;currentBlock=0;owners(s,true);sourceForce(s);
#else
  if(!advanceRecoveredReverbControls(s,true))throw std::runtime_error("Force failed");
#endif
  std::vector<std::array<float,64>> results(blocks);
  for(unsigned block=0;block<blocks;++block){Guarded<std::array<float,64>> audio;read(in,audio.value);automate(s,n,block);
#ifdef LATE_REFERENCE_X86
   currentCase=n;currentBlock=block;invokeReverbScheduler(s.bytes.data());float* channels[]{audio.value.data(),audio.value.data()+32};reinterpret_cast<Function>(0x14058dfe0)(s.bytes.data()+0x1c0,channels);
#else
   if(!advanceRecoveredReverbControls(s))throw std::runtime_error("Advance failed");processRecoveredReverbBlock32(audio.value.data(),audio.value.data()+32,*reinterpret_cast<ReverbProcessingState*>(s.bytes.data()+0x1c0));
#endif
   audio.check();state->check();results[block]=audio.value;
  }
#ifdef LATE_REFERENCE_X86
  owners(s,false);
#endif
  canonical(s);write(out,blocks);write(out,s);for(const auto& a:results)write(out,a);
 }if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<count<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
