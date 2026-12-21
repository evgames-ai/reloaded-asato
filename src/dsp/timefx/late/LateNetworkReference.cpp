#include "RecoveredLateNetworkA.hpp"
#include <algorithm>
#include <cmath>
#include <cstring>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <vector>
#ifdef LATE_REFERENCE_X86
#include "../../ReviewedPeImage.hpp"
#endif
using namespace reloaded::dsp::timefx::late;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failure");}
template<class T>struct Guarded {std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
Guarded(){before.fill(0xa5);after.fill(0x5a);}void check()const{if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}};
void fixtures(const char* path){
 std::ofstream out(path,std::ios::binary);const std::array<char,8> magic{'N','D','S','P','L','N','A','1'};write(out,magic);const std::uint32_t cases=32;write(out,cases);
 for(unsigned n=0;n<cases;++n){
  LateNetworkAState s{};s.oscillatorX=1;s.oscillatorY=0;s.oscillatorIncrement=.003351031f;s.oscillator2X=-1;s.oscillator2Y=0;s.oscillator2Increment=.004179f;
  s.predelaySamples=std::array<unsigned,4>{0,32,1000,8191}[n%4];s.feedback=std::array<float,4>{0,.4f,.75f,.95f}[n%4];s.modulationScale=std::array<unsigned,4>{0,1,2,8}[(n/4)%4];
  s.previousModulation={float(n%5)-2,float(n%7)-3,float(n%3)-1,float(n%9)-4};
  for(unsigned j=0;j<8;++j){auto& f=s.filters[j];f.sampleRate=48000;f.frequency=1000+100*j;f.q=.707f;f.gain=1;f.type=8;f.scale=1;
   f.coefficients={.3f,.1f,.03f,-.4f,.1f};f.history={float(n%3)*.0001f,float(j%3)*-.0001f,123.0f,-456.0f};}
  for(unsigned j=0;j<18;++j){auto& r=s.rings[j];r.size=8192;r.writeIndex=std::array<unsigned,4>{0,1,8160,8191}[(n+j)%4];r.samples=nullptr;}
  const bool stream=n>=24;const std::uint32_t blocks=stream?2048:4;write(out,blocks);write(out,s);
  for(unsigned j=0;j<18;++j){std::array<float,8192> ring{};if(!stream)for(unsigned i=0;i<ring.size();++i)ring[i]=float(std::sin((i+j*43+n)*.1723)*.05);write(out,ring);}
  for(unsigned b=0;b<blocks;++b){std::array<float,64> audio;for(unsigned i=0;i<32;++i){unsigned t=b*32+i;float x=n%4==0?(t==0?1.0f:0.0f):(n%4==1?.05f:(n%4==2?float(.2*std::sin(t*.171)):float(.12*std::sin(t*.731)+.05*std::sin(t*.031))));audio[i]=x;audio[32+i]=(n%3==0?-1.0f:.7f)*x;}write(out,audio);}
 }
}
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}
 if(argc!=4)throw std::runtime_error("Usage: network PE cases output");
#ifdef LATE_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
  {0x1406262f0,3996,true},{0x14218d8b0,528,true},{0x14218d2c0,612,true},
  {0x14218cd00,1402,true},{0x142188300,544,true},{0x1403e9630,11,true},
  {0x145ce1180,16,false},{0x145ce1140,16,false},{0x145ce1120,16,false},
  {0x145ce10f0,16,false},{0x145ce1370,16,false},{0x145cdf870,4,false},{0x145cdfba0,4,false},
 };
 reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
 using Kernel=void(__attribute__((ms_abi))*)(void*,float*,float*,const float*,const float*);
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'N','D','S','P','L','N','A','1'})throw std::runtime_error("Magic");
 std::uint32_t cases;read(in,cases);if(cases>128)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);
 for(unsigned n=0;n<cases;++n){std::uint32_t blocks;read(in,blocks);if(blocks<1||blocks>4096)throw std::runtime_error("Block bound");Guarded<LateNetworkAState> s;read(in,s.value);
  std::array<std::vector<float>,18> rings;
  for(unsigned j=0;j<18;++j){auto& r=s.value.rings[j];if(r.size<4600||r.size>65536||r.writeIndex>=r.size)throw std::runtime_error("Ring bound");rings[j].resize(r.size+32);std::fill_n(rings[j].data(),16,12345.0f);std::fill_n(rings[j].data()+16+r.size,16,-12345.0f);in.read(reinterpret_cast<char*>(rings[j].data()+16),r.size*4);if(!in)throw std::runtime_error("Ring truncated");r.samples=rings[j].data()+16;}
  std::vector<std::array<float,64>> results(blocks);
  for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,64>> input,audio;read(in,input.value);audio.value.fill(12345.0f);
#ifdef LATE_REFERENCE_X86
   reinterpret_cast<Kernel>(0x1406262f0)(&s.value,audio.value.data(),audio.value.data()+32,input.value.data(),input.value.data()+32);
#else
   processLateNetworkABlock32(audio.value.data(),audio.value.data()+32,input.value.data(),input.value.data()+32,s.value);
#endif
   input.check();audio.check();s.check();results[b]=audio.value;
  }
  write(out,blocks);for(auto& r:s.value.rings)r.samples=nullptr;write(out,s.value);
  for(unsigned j=0;j<18;++j){const auto& r=rings[j];const auto count=s.value.rings[j].size;if(!std::all_of(r.begin(),r.begin()+16,[](auto x){return x==12345.0f;})||!std::all_of(r.end()-16,r.end(),[](auto x){return x==-12345.0f;}))throw std::runtime_error("Ring canary");out.write(reinterpret_cast<const char*>(r.data()+16),count*4);}
  for(const auto& a:results)write(out,a);
 }
 if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<cases<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
