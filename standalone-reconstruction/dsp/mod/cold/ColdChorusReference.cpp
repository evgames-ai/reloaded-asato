#include "ColdChorusCase.hpp"
#include <fstream>
#include <iostream>
#ifdef COLD_CHORUS_X86
#include "../../ReviewedPeImage.hpp"
#include "../../amps/AmpFarLiteralReference.hpp"
#include "ColdChorusOriginal.hpp"
#else
#include "ColdChorusContract.hpp"
#ifdef COLD_CHORUS_SOURCE_PRODUCTION
#include "../RecoveredModChorusLifecycle.hpp"
#endif
#endif
using namespace reloaded::dsp::mod;
using namespace reloaded::dsp::mod::cold_reference;
int main(int argc,char**argv){try{
 if(argc==3&&std::string(argv[1])=="--corpus"){
  std::ofstream f(argv[2],std::ios::binary);write(f,magic);write(f,cases);
  for(unsigned n=0;n<cases;++n){Input i{n,(n/5)%2,std::array<float,5>{22050,44100,48000,88200,96000}[n%5],std::array<float,4>{0,.5f,1,.1937f}[n/10],std::array<float,4>{0,.5f,1,.673f}[n/10],std::array<float,4>{-12,-3,0,9}[n/10]};write(f,i);for(unsigned b=0;b<blocks;++b)write(f,audio(n,b));}return 0;
 }
 if(argc!=4)throw std::runtime_error("Expected PE corpus output");
#ifdef COLD_CHORUS_X86
 const reloaded::oracle::Region regions[]{
#include "ColdChorusRegions.inc"
 };
 reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));reloaded::oracle::AmpFarLiteralReference far(argv[1]);installFixedAllocatorShims();
 std::ofstream raw(std::string(argv[3])+".raw",std::ios::binary);
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);std::array<char,8>m;read(in,m);if(m!=magic)throw std::runtime_error("Magic");std::uint32_t count;read(in,count);if(count!=cases)throw std::runtime_error("Count");
 std::uint64_t snapshots=0,processed=0,allocations=0;
 for(unsigned n=0;n<count;++n){Input i;read(in,i);valid(i);Guarded<ModChorusState>s;Guarded<ModClockState>clock;
#ifdef COLD_CHORUS_X86
  Original original;allocations+=original.storage.allocationCount;original.semantic(s.value,clock.value);original.dump(raw,i,0);
#elif defined(COLD_CHORUS_PRODUCTION)
  prepareModChorus(i.sampleRate,i.rate,i.intensity,i.outputDb,i.mode,s.value);prepareModClock(clock.value,i.sampleRate,s.value.frequency);
#elif defined(COLD_CHORUS_SOURCE_PRODUCTION)
  initializeModChorusSource(s.value,clock.value);
#else
  initializeContract(s.value,clock.value);
#endif
#ifndef COLD_CHORUS_PRODUCTION
  snapshot(out,i,0,{},s.value,clock.value);++snapshots;
#endif
#ifdef COLD_CHORUS_X86
  original.prepare(i.sampleRate);original.semantic(s.value,clock.value);original.dump(raw,i,1);
#elif defined(COLD_CHORUS_SOURCE_PRODUCTION)
  prepareModChorusSource(i.sampleRate,s.value,clock.value);
#elif !defined(COLD_CHORUS_PRODUCTION)
  prepareContract(i.sampleRate,s.value,clock.value);
#endif
#ifndef COLD_CHORUS_PRODUCTION
  snapshot(out,i,1,{},s.value,clock.value);++snapshots;
#endif
#ifdef COLD_CHORUS_X86
  original.force(i);original.semantic(s.value,clock.value);original.dump(raw,i,2);
#elif defined(COLD_CHORUS_SOURCE_PRODUCTION)
  prepareModChorusSourceSelected(i.sampleRate,i.rate,i.intensity,i.outputDb,i.mode,s.value,clock.value);
#elif !defined(COLD_CHORUS_PRODUCTION)
  deliverPrivateControls(i.rate,i.intensity,i.outputDb,i.mode,s.value,clock.value);
#endif
  snapshot(out,i,2,{},s.value,clock.value);++snapshots;
  for(unsigned b=0;b<blocks;++b){Guarded<std::array<float,32>>x;read(in,x.value);for(float v:x.value)if(!std::isfinite(v)||std::fabs(v)>.5f)throw std::runtime_error("Audio input domain");
#ifdef COLD_CHORUS_X86
   original.process(x.value);original.semantic(s.value,clock.value);
#else
   processModChorusClockedBlock32(x.value.data(),s.value,clock.value,nullptr);
#endif
   x.check();s.check();clock.check();for(float v:x.value)if(!std::isfinite(v))throw std::runtime_error("Nonfinite audio");snapshot(out,i,b+3,x.value,s.value,clock.value);++snapshots;++processed;
  }
#ifdef COLD_CHORUS_X86
  original.dump(raw,i,blocks+2);
#endif
 }
 if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");
 std::cout<<"{\"cases\":"<<count<<",\"snapshots\":"<<snapshots<<",\"audio_blocks\":"<<processed<<",\"snapshot_bytes\":"<<packet<<",\"allocation_requests\":"<<allocations<<",\"canaries_unchanged\":true}\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
