// Runs only the explicitly copied, allocation-free numeric constructors and
// prepare routines. No host class, loader, imports, TLS or Windows API calls.
#include "RecoveredReverbProcessing.hpp"
#include "RecoveredLatePreparation.hpp"
#include "../tape/RecoveredTapeControls.hpp"
#include "../../ReviewedPeImage.hpp"
#include "../../amps/AmpFarLiteralReference.hpp"
#include <algorithm>
#include <csignal>
#include <cstdio>
#include <cstring>
#include <fstream>
#include <iostream>
#include <memory>
#include <sys/ucontext.h>
using namespace reloaded::dsp::timefx::late;
using reloaded::dsp::timefx::tape::TapeControlParameter;
namespace {
void diagnostic(int sig,siginfo_t* info,void* context){auto* c=reinterpret_cast<ucontext_t*>(context);std::fprintf(stderr,"signal=%d rip=%llx fault=%p\n",sig,static_cast<unsigned long long>(c->uc_mcontext->__ss.__rip),info->si_addr);_Exit(128+sig);}
struct alignas(32) Object {std::array<std::uint8_t,64>before;std::array<std::uint8_t,0x92e88> bytes;std::array<std::uint8_t,64>after;};
template<class T>T& at(Object& s,unsigned o){return *reinterpret_cast<T*>(s.bytes.data()+o);}
constexpr std::pair<unsigned,unsigned> groups[]{{0,7},{0x62060,2},{0x650,8},{0xad0,7},{0x33f30,6},{0x340f0,5},{0x3e8,5},{0x200,5}};
void save(Object& s,const std::string& path){
 const auto base=reinterpret_cast<std::uintptr_t>(s.bytes.data());
 for(const auto [offset,count]:groups)for(unsigned j=0;j<count;++j){const auto atOffset=offset+j*64;auto& p=at<TapeControlParameter>(s,atOffset);
  if(p.callback){if(p.owner<base||p.owner>=base+s.bytes.size())throw std::runtime_error("Owner escaped");std::cout<<std::hex<<atOffset<<','<<p.callback<<','<<(p.owner-base)<<std::dec<<','<<p.minimum<<','<<p.maximum<<','<<p.skew<<'\n';p.owner=p.owner-base+1;}}
 for(auto& r:at<LateNetworkAState>(s,0xc90).rings)r.samples=nullptr;
 for(auto& r:at<LateNetworkBState>(s,0x34230).rings)r.samples=nullptr;
 if(!std::all_of(s.before.begin(),s.before.end(),[](auto x){return x==0xa5;})||!std::all_of(s.after.begin(),s.after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Object canary");
 std::ofstream out(path,std::ios::binary);out.write(reinterpret_cast<const char*>(s.bytes.data()),s.bytes.size());if(!out)throw std::runtime_error("Write failure");
}
}
int main(int argc,char** argv){try{if(argc!=4)throw std::runtime_error("Usage PE output phase(construct|prepare)");
 struct sigaction action{};action.sa_sigaction=diagnostic;action.sa_flags=SA_SIGINFO;sigaction(SIGSEGV,&action,nullptr);sigaction(SIGBUS,&action,nullptr);
 const reloaded::oracle::Region regions[]{
#include "LateConstructorRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);
 auto s=std::make_unique<Object>();s->before.fill(0xa5);s->after.fill(0x5a);s->bytes.fill(0);
 using Constructor=void(__attribute__((ms_abi))*)(void*);reinterpret_cast<Constructor>(0x14058c130)(s->bytes.data());
 if(std::string(argv[3])=="prepare"){using Prepare=void(__attribute__((ms_abi))*)(void*,float);reinterpret_cast<Prepare>(0x14058d6a0)(s->bytes.data()+0x1c0,48000.0f);}
 else if(std::string(argv[3])!="construct")throw std::runtime_error("Phase");
 save(*s,argv[2]);
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
