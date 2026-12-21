#include "RecoveredDoublerPrimitives.hpp"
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
#endif
using namespace reloaded::dsp::doubler;
namespace {
template<class T>void read(std::istream& f,T& v){f.read(reinterpret_cast<char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Truncated input");}
template<class T>void write(std::ostream& f,const T& v){f.write(reinterpret_cast<const char*>(&v),sizeof(v));if(!f)throw std::runtime_error("Write failure");}
template<class T>struct Guarded {
 std::array<std::uint8_t,64> before;alignas(32)T value;std::array<std::uint8_t,64> after;
 Guarded(){before.fill(0xa5);after.fill(0x5a);std::memset(&value,0,sizeof(value));}
 void check()const{if(!std::all_of(before.begin(),before.end(),[](auto x){return x==0xa5;})||!std::all_of(after.begin(),after.end(),[](auto x){return x==0x5a;}))throw std::runtime_error("Canary changed");}
};
std::uint32_t randomWord(std::uint32_t& s){s^=s<<13;s^=s>>17;s^=s<<5;return s;}
void fixtures(const char* path){std::ofstream out(path,std::ios::binary);write(out,std::array<char,8>{'D','O','U','B','P','R','M','1'});const unsigned cases=72;write(out,cases);
 for(unsigned n=0;n<cases;++n){const unsigned kind=n<32?0:n<64?1:2;const unsigned blocks=kind==2?4096:(n%4==0?2048:32);write(out,kind);write(out,blocks);
  if(kind==0){DoublerDetectorState s{};initialiseDoublerDetector(s);s.threshold=std::array<float,4>{1.0e-6f,.001f,.01f,.1f}[n%4];if(n&1){s.cooldown=n%7;s.power=.00003f;for(auto& b:s.bands){b.first=.0001f;b.second=.0002f;}}write(out,s);}
  else if(kind==1){DoublerAdaptiveDelay s{};s.lastBlock=-1;s.carriedBlock=127;s.writeIndex=(n*29%100)*32;s.periodCounter=n%8==7?0x7ffffff0:n*11;s.sampleRate=48000;s.samplesPerMillisecond=48;s.millisecondsPerSample=1000.0f/48000;s.maximumMilliseconds=65;s.activeMilliseconds=6;s.targetMilliseconds=15;s.delaySamples=std::array<int,4>{48,300,3100,3199}[n%4];s.previousDelaySamples=48;s.randomMilliseconds=15;s.fading=n&1;s.fadeSeconds=.0079f;s.fadeLength=std::array<int,4>{1,31,32,379}[n%4];s.fadePosition=n%3;s.fadeReciprocal=1.0f/s.fadeLength;s.blockIndex=s.writeIndex>>5;s.searchWidth=std::array<int,4>{10,100,1000,3000}[n%4];s.historyThreshold=2.5;s.acceptanceSpan=4.6;s.opaque74=4.6;s.previousCandidate=-1;s.searchAnchor=n*43%3200;write(out,s);
   std::array<float,3200> samples;for(unsigned i=0;i<3200;++i)samples[i]=float(.2*std::sin((i+n)*.063));write(out,samples);
   std::array<std::int8_t,100> flags;std::array<std::int32_t,100> periods;for(unsigned i=0;i<100;++i){flags[i]=(i%3==0)?-static_cast<int>((i+99)%100):static_cast<int>(i%32);periods[i]=20+(i*n)%500;}write(out,flags);write(out,periods);
  }else{DoublerRandomRange s{};initialiseDoublerRandom(s);for(unsigned i=0;i<(n-64)*93;++i)nextDoublerRandom(s.random);s.lower=-.25f*n;s.upper=.1f*n;write(out,s);}
  if(kind<2){std::uint32_t seed=n+147239u;for(unsigned b=0;b<blocks;++b){std::array<float,32> input{};for(unsigned i=0;i<32;++i){unsigned t=b*32+i;float x;
    switch(n%8){case 0:x=t%2048==0?.8f:0;break;case 1:x=t%1024<16?.5f:0;break;case 2:x=float(.3*std::sin(t*.0123));break;case 3:x=float(.1*std::sin(t*.731)+.2*std::sin(t*.091));break;case 4:x=float(int(randomWord(seed)%20001)-10000)*.00003f;break;case 5:x=((t/64)%2)?0.0f:.1f;break;case 6:x=t%2?.2f:-.2f;break;default:x=0.0f;}
    if(kind==1&&n%8==7&&t==20)x=-.1f;
    input[i]=x;
   }write(out,input);}}
 }
}
}
int main(int argc,char** argv){try{
 if(argc==3&&std::string(argv[1])=="--fixtures"){fixtures(argv[2]);return 0;}
 if(argc!=4)throw std::runtime_error("Usage: reference PE input output");
#ifdef DOUBLER_REFERENCE_X86
 const reloaded::oracle::Region regions[]{
#include "DoublerPrimitiveRegions.inc"
 };
 reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);
 std::cerr<<"MXCSR="<<_mm_getcsr()<<'\n';
 using Init=void(__attribute__((ms_abi))*)(void*);
 using Detector=unsigned char(__attribute__((ms_abi))*)(void*,const float*);
 using Rand=std::uint32_t(__attribute__((ms_abi))*)(void*);
 using Writer=void(__attribute__((ms_abi))*)(void*,const float*);
 using Reader=void(__attribute__((ms_abi))*)(void*,float*);
 using Select=int(__attribute__((ms_abi))*)(void*,int*);
 using Match=int(__attribute__((ms_abi))*)(void*,int,int,float,float);
#else
 std::uint64_t fpcr;__asm__ volatile("mrs %0, fpcr":"=r"(fpcr));std::cerr<<"FPCR="<<fpcr<<'\n';
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8> magic;read(in,magic);if(magic!=std::array<char,8>{'D','O','U','B','P','R','M','1'})throw std::runtime_error("Magic");unsigned cases;read(in,cases);if(cases!=72)throw std::runtime_error("Case bound");write(out,magic);write(out,cases);unsigned triggers=0;
 for(unsigned n=0;n<cases;++n){unsigned kind,blocks;read(in,kind);read(in,blocks);if(kind>2||blocks<1||blocks>4096)throw std::runtime_error("Bounds");std::ostringstream result(std::ios::binary);write(result,kind);write(result,blocks);
  if(kind==0){Guarded<DoublerDetectorState> state,constructed;read(in,state.value);
#ifdef DOUBLER_REFERENCE_X86
   reinterpret_cast<Init>(0x140628fb0)(&constructed.value);
#else
   initialiseDoublerDetector(constructed.value);
#endif
   constructed.check();write(result,constructed.value);
   for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,32>> input;read(in,input.value);
#ifdef DOUBLER_REFERENCE_X86
    const std::uint8_t trigger=reinterpret_cast<Detector>(0x1406293a0)(&state.value,input.value.data());
#else
    const std::uint8_t trigger=processDoublerDetectorBlock32(state.value,input.value.data());
#endif
    triggers+=trigger;write(result,trigger);input.check();state.check();
   }write(result,state.value);
  }else if(kind==1){Guarded<DoublerAdaptiveDelay> state;Guarded<std::array<float,3200>> samples;Guarded<std::array<std::int8_t,100>> flags;Guarded<std::array<int,100>> periods;read(in,state.value);read(in,samples.value);read(in,flags.value);read(in,periods.value);
   auto& s=state.value;s.samples=samples.value.data();s.crossingOffsets=flags.value.data();s.periods=periods.value.data();if(s.writeIndex<0||s.writeIndex>=3200||s.writeIndex%32||s.delaySamples<0||s.delaySamples>3199)throw std::runtime_error("Ring bound");
   for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,32>> input,audio;read(in,input.value);
#ifdef DOUBLER_REFERENCE_X86
    reinterpret_cast<Writer>(0x1421910c0)(&s,input.value.data());
#else
    writeDoublerAdaptiveBlock32(s,input.value.data());
#endif
    int period=0,offset=-10000,candidate=0;
    if(b%7==0){s.searchAnchor=(s.writeIndex+3200-static_cast<int>((3+(n%17))*48))%3200;
#ifdef DOUBLER_REFERENCE_X86
     offset=reinterpret_cast<Select>(0x142190e10)(&s,&period);candidate=reinterpret_cast<Match>(0x142190a80)(&s,period,offset,4.6f,4.6f);
#else
     offset=selectDoublerReferencePeriod(s,period);candidate=matchDoublerPeriod(s,period,offset,4.6f,4.6f);
#endif
     int delay=s.writeIndex-candidate;if(delay<0)delay+=3200;s.fading=1;s.fadePosition=0;s.targetMilliseconds=float(delay)*s.millisecondsPerSample;
    }
#ifdef DOUBLER_REFERENCE_X86
    reinterpret_cast<Reader>(0x142190710)(&s,audio.value.data());
#else
    readDoublerAdaptiveBlock32(s,audio.value.data());
#endif
    write(result,period);write(result,offset);write(result,candidate);write(result,audio.value);s.writeIndex=(s.writeIndex+32)%3200;s.blockIndex=s.writeIndex>>5;
    state.check();samples.check();flags.check();periods.check();input.check();audio.check();
   }
   s.samples=nullptr;s.crossingOffsets=nullptr;s.periods=nullptr;write(result,s);write(result,samples.value);write(result,flags.value);write(result,periods.value);
  }else{Guarded<DoublerRandomRange> state,constructed;read(in,state.value);
#ifdef DOUBLER_REFERENCE_X86
   reinterpret_cast<Init>(0x140628ee0)(&constructed.value);
#else
   initialiseDoublerRandom(constructed.value);
#endif
   constructed.check();write(result,constructed.value);
   for(unsigned b=0;b<blocks;++b){
#ifdef DOUBLER_REFERENCE_X86
    auto value=reinterpret_cast<Rand>(0x14218eaa0)(&state.value.random);
#else
    auto value=nextDoublerRandom(state.value.random);
#endif
    write(result,value);state.check();
   }write(result,state.value);
  }
  const std::string payload=result.str();const unsigned size=payload.size();write(out,size);out.write(payload.data(),size);
 }
 if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");std::cerr<<"cases="<<cases<<" triggers="<<triggers<<" canaries=unchanged\n";
 }catch(const std::exception& e){std::cerr<<e.what()<<'\n';return 1;}}
