#include "RecoveredDoublerGraphMute.hpp"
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
#endif
using namespace reloaded::dsp::doubler;
namespace {
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failure");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32)T value{};std::array<std::uint8_t,64> after;
 Guarded(){before.fill(0xa5);after.fill(0x5a);}void check()const{if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
template<class T>void put(void* p,unsigned offset,T value){std::memcpy(static_cast<std::uint8_t*>(p)+offset,&value,sizeof(T));}
template<class T>T get(const void* p,unsigned offset){T value;std::memcpy(&value,static_cast<const std::uint8_t*>(p)+offset,sizeof(T));return value;}
void copyStorage(DoublerSourceState& s,DoublerStorage& v){v.adaptive=*s.core.adaptive;std::copy_n(s.core.ring,3200,v.ring.data());std::copy_n(s.core.crossings,100,v.crossings.data());std::copy_n(s.core.periods,100,v.periods.data());s.core.adaptive=&v.adaptive;s.core.ring=v.ring.data();s.core.crossings=v.crossings.data();s.core.periods=v.periods.data();v.adaptive.samples=v.ring.data();v.adaptive.crossingOffsets=v.crossings.data();v.adaptive.periods=v.periods.data();}
void exportState(std::ostream& out,DoublerSourceState s){DoublerStorage v{};copyStorage(s,v);s.core.adaptive=nullptr;s.core.ring=nullptr;s.core.crossings=nullptr;s.core.periods=nullptr;v.adaptive.samples=nullptr;v.adaptive.crossingOffsets=nullptr;v.adaptive.periods=nullptr;for(auto& p:s.parameters)p.owner=0;write(out,s);write(out,v);}
std::uint32_t word(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
#ifdef DOUBLER_REFERENCE_X86
using Update=void(__attribute__((ms_abi))*)(void*,unsigned char);
using Duration=void(__attribute__((ms_abi))*)(void*,float);
using Process=void(__attribute__((ms_abi))*)(void*,float***,void*);
using Muted=std::uint64_t(__attribute__((ms_abi))*)(void*,unsigned char);
#endif
}
int main(int argc,char**argv){try{
 if(argc!=3)throw std::runtime_error("Usage: graph-reference PE output");
#ifdef DOUBLER_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
#include "DoublerGraphRegions.inc"
 };reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);
#endif
 std::ofstream out(argv[2],std::ios::binary);write(out,std::array<char,8>{'D','O','U','B','M','U','T','1'});const unsigned cases=48;write(out,cases);unsigned processed=0,frozen=0;
 for(unsigned n=0;n<cases;++n){RecoveredDoubler d;DoublerSettings settings;settings.spreadMilliseconds=std::array<float,3>{3,6,20}[n%3];settings.dryDecibels=-8.940696716308594e-7f;settings.fxDecibels=1.299999117851257f;d.prepare(48000,settings);Guarded<DoublerGraphMuteState> state;const bool initialMuted=n%2;prepareDoublerGraphMute(state.value,initialMuted);
  Guarded<DoublerSourceState> originalSource;Guarded<DoublerStorage> originalStorage;originalSource.value=d.state();copyStorage(originalSource.value,originalStorage.value);
  Guarded<std::array<std::uint8_t,0x1c8>> raw;Guarded<std::array<float,64>> copy;std::array<float*,2> copies{copy.value.data(),copy.value.data()+32};
  auto& bytes=raw.value;put(bytes.data(),0,std::uint64_t(0x145cd1940));put(bytes.data(),8,std::uint32_t(32));put(bytes.data(),0x18,std::uint32_t(2));put(bytes.data(),0x1c,std::uint32_t(2));put(bytes.data(),0x10,std::uint8_t(initialMuted));put(bytes.data(),0x14,std::uint8_t(1));
  put(bytes.data(),0x40,reinterpret_cast<std::uintptr_t>(copies.data()));put(bytes.data(),0x48,reinterpret_cast<std::uintptr_t>(copies.data()+2));put(bytes.data(),0x50,reinterpret_cast<std::uintptr_t>(copies.data()+2));
  const auto bind=[&](unsigned offset,auto& gains){put(bytes.data(),offset,reinterpret_cast<std::uintptr_t>(gains.data()));put(bytes.data(),offset+8,reinterpret_cast<std::uintptr_t>(gains.data()+2));put(bytes.data(),offset+16,reinterpret_cast<std::uintptr_t>(gains.data()+2));};
  bind(0x58,state.value.dry);bind(0x70,state.value.wet);bind(0x88,state.value.pre);put(bytes.data(),0xb4,.01f);put(bytes.data(),0xb8,1.0f);put(bytes.data(),0xbc,1.0f);put(bytes.data(),0xc0,1.0f);
#ifdef DOUBLER_REFERENCE_X86
  reinterpret_cast<Duration>(0x14214ab20)(bytes.data(),.01f);reinterpret_cast<Update>(0x14214b3c0)(bytes.data(),1);
#endif
  const unsigned blocks=n<16?32:4096;std::ostringstream result(std::ios::binary);write(result,blocks);
  std::uint32_t seed=0x7391a2+n;const unsigned interval=std::array<unsigned,8>{1,5,15,16,73,127,521,1000}[n%8];
  auto invariant=bytes;invariant[0x10]=0;invariant[0x14]=0;
  for(unsigned b=0;b<blocks;++b){if(b%interval==0){const bool muted=((b/interval+n)%3)!=0;
#ifdef DOUBLER_REFERENCE_X86
    reinterpret_cast<Muted>(0x14057e8f0)(reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(bytes.data())-0x88),muted);
#else
    setDoublerGraphMuted(state.value,muted);
#endif
   }
   Guarded<std::array<float,64>> audio;for(unsigned i=0;i<32;++i){const unsigned t=b*32+i;float x=n%4==0?(t%2048==0?.7f:0.0f):(n%4==1?float(.2*std::sin(t*.123)):(n%4==2?.1f:float(int(word(seed)%20001)-10000)*.00003f));audio.value[i]=x;audio.value[i+32]=n%3==0?float(.2*std::sin(t*.313)):(t%1777<300?x:.001f*x);}
   const auto before=state.value.wet[0];
#ifdef DOUBLER_REFERENCE_X86
   float* channels[]{audio.value.data(),audio.value.data()+32};float** channelPointer=channels;reinterpret_cast<Process>(0x140601030)(bytes.data(),&channelPointer,reinterpret_cast<void*>(reinterpret_cast<std::uintptr_t>(&originalSource.value)-0x2c0));state.value.muted=get<std::uint8_t>(bytes.data(),0x10);state.value.dirty=get<std::uint8_t>(bytes.data(),0x14);
   auto after=bytes;after[0x10]=0;after[0x14]=0;if(invariant!=after)throw std::runtime_error("Unexpected mixer prefix mutation");
#else
   processDoublerGraphMutedBlock32(audio.value.data(),audio.value.data()+32,d,state.value);
#endif
   if(before.current==0&&before.step==0&&state.value.wet[0].current==0&&state.value.wet[0].step==0)++frozen;else ++processed;
   write(result,audio.value);raw.check();state.check();copy.check();originalSource.check();originalStorage.check();audio.check();
  }
  write(result,state.value);
#ifdef DOUBLER_REFERENCE_X86
  exportState(result,originalSource.value);
#else
  exportState(result,d.state());
#endif
  const auto payload=result.str();const unsigned size=payload.size();write(out,size);out.write(payload.data(),size);
 }
 std::cerr<<"cases="<<cases<<" active_or_transition="<<processed<<" fully_frozen="<<frozen<<" canaries=unchanged\n";
 }catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
