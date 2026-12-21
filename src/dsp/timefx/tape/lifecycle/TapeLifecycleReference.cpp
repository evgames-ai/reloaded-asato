#include "TapeLifecycleCase.hpp"
#include <fstream>
#include <iostream>
#include <vector>
#ifdef TAPE_LIFECYCLE_X86
#include "../../../ReviewedPeImage.hpp"
#include "../../../amps/AmpFarLiteralReference.hpp"
#else
#include "../RecoveredTapeLifecycle.hpp"
#endif
using namespace tape_lifecycle_reference;
int main(int argc,char**argv){try{
 if(argc!=4)throw std::runtime_error("Expected PE corpus output");
#ifdef TAPE_LIFECYCLE_X86
 const reloaded::oracle::Region regions[]{
#include "TapeLifecycleRegions.inc"
 };
 reloaded::oracle::ReviewedPeImage image(argv[1],regions,std::size(regions));
 reloaded::oracle::AmpFarLiteralReference far(argv[1]);
 // Only the stack-probe platform shim is replaced; all three tested bodies
 // and every arithmetic/helper body remain original PE bytes.
 const auto page=std::uint64_t(sysconf(_SC_PAGESIZE));const auto base=0x1415fb3d0ull&~(page-1);
 if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_WRITE))throw std::runtime_error("Stack shim RW");
 *reinterpret_cast<std::uint8_t*>(0x1415fb3d0)=0xc3;
 if(mprotect(reinterpret_cast<void*>(base),page,PROT_READ|PROT_EXEC))throw std::runtime_error("Stack shim RX");
 using Prepare=void(__attribute__((ms_abi)) *)(void*,float);
 using Reset=void(__attribute__((ms_abi)) *)(void*);
 using Process=void(__attribute__((ms_abi)) *)(void*,float**);
 const float*wow=reinterpret_cast<const float*>(0x145c65810ull),*flutter=reinterpret_cast<const float*>(0x145c6f150ull);
#else
 const float*wow=recoveredWowTable().data(),*flutter=recoveredFlutterTable().data();
#endif
 std::ifstream in(argv[2],std::ios::binary);std::ofstream out(argv[3],std::ios::binary);
 std::array<char,8> m;read(in,m);if(m!=magic)throw std::runtime_error("Magic");
 std::uint32_t count;read(in,count);if(count<1||count>256)throw std::runtime_error("Case count");
 std::uint64_t snapshots=0,prepareCount=0,resetCount=0,blocks=0,bytes=0,fullRingSnapshots=0;
 for(unsigned n=0;n<count;++n){
  CaseHeader h;read(in,h);if(h.id!=n)throw std::runtime_error("Case ID");
  Guarded<TapeCoreState>s;Guarded<TapeSaturationArena>a;Guarded<Readers>r;
  read(in,s.value);read(in,a.value);read(in,r.value);validate(h,s.value,r.value);
  const unsigned ringCount=s.value.ring.size;
  std::vector<float>ring(ringCount+32);std::fill_n(ring.data(),16,12345.0f);std::fill_n(ring.data()+16+ringCount,16,-12345.0f);
  in.read(reinterpret_cast<char*>(ring.data()+16),ringCount*4);if(!in)throw std::runtime_error("Ring truncated");
  bind(s.value,a.value,r.value,ring.data()+16,wow,flutter);
  for(unsigned e=0;e<h.events;++e){
   Event event;read(in,event);if(event.saveFullRing>1||event.operation>2||(event.operation!=2&&!event.saveFullRing))throw std::runtime_error("Operation");
   Guarded<Audio>x;x.value=event.input;
   validate(h,s.value,r.value);checkPointers(s.value,a.value,r.value,ring.data()+16,wow,flutter);
   if(event.operation==0){
#ifdef TAPE_LIFECYCLE_X86
    reinterpret_cast<Prepare>(0x14061e190ull)(&s.value,h.sampleRate);
#else
    if(!prepareTapeCoreNoAllocation(s.value,a.value,h.sampleRate))throw std::runtime_error("Portable prepare refused");
#endif
    ++prepareCount;
   }else if(event.operation==1){
#ifdef TAPE_LIFECYCLE_X86
    reinterpret_cast<Reset>(0x14061e000ull)(&s.value);
#else
    resetTapeCoreSource(s.value,a.value);
#endif
    ++resetCount;
   }else{
    for(float v:x.value)if(!std::isfinite(v)||std::fabs(v)>.5f)throw std::runtime_error("Input domain");
#ifdef TAPE_LIFECYCLE_X86
    float*channels[]{x.value.data(),x.value.data()+32};reinterpret_cast<Process>(0x14061e5e0ull)(&s.value,channels);
#else
    processTapeCoreBlock32(x.value.data(),x.value.data()+32,s.value,a.value);
#endif
    for(float v:x.value)if(!std::isfinite(v))throw std::runtime_error("Nonfinite output");++blocks;
   }
   s.check();a.check();r.check();x.check();checkPointers(s.value,a.value,r.value,ring.data()+16,wow,flutter);
   for(unsigned j=0;j<16;++j)if(ring[j]!=12345.0f||ring[ringCount+16+j]!=-12345.0f)throw std::runtime_error("Ring canary");
   auto copy=s.value;auto readers=r.value;canonical(copy,readers);
   const auto savedRing=event.saveFullRing?ringCount:0u;
   SnapshotHeader sh{n,e,event.operation,savedRing};write(out,sh);write(out,x.value);write(out,copy);write(out,a.value);write(out,readers);
   if(savedRing){out.write(reinterpret_cast<const char*>(ring.data()+16),savedRing*4);++fullRingSnapshots;}if(!out)throw std::runtime_error("Snapshot output");
   bytes+=sizeof(sh)+sizeof(Audio)+sizeof(copy)+sizeof(a.value)+sizeof(readers)+savedRing*4;++snapshots;
  }
 }
 if(in.peek()!=std::char_traits<char>::eof())throw std::runtime_error("Trailing input");
 std::cout<<"{\"cases\":"<<count<<",\"snapshots\":"<<snapshots<<",\"prepare_calls\":"<<prepareCount<<",\"reset_calls\":"<<resetCount<<",\"post_audio_blocks\":"<<blocks<<",\"full_ring_snapshots\":"<<fullRingSnapshots<<",\"snapshot_bytes_total\":"<<bytes<<",\"all_canaries_unchanged\":true,\"owned_pointers_unchanged\":true}\n";
}catch(const std::exception&e){std::cerr<<e.what()<<'\n';return 1;}}
