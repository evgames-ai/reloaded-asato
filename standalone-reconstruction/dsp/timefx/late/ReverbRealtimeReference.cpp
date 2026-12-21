#include "RecoveredReverb.hpp"
#include "RecoveredLatePreparation.hpp"
#include <cstring>
#include <fstream>
#include <memory>
#include <string>
#include <array>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <new>

namespace {
bool tracking=false;
std::size_t allocations=0,deallocations=0;
void* allocate(std::size_t bytes,std::size_t alignment=0){
 if(tracking)++allocations;void*p=nullptr;
 if(alignment){if(posix_memalign(&p,alignment,bytes?bytes:1))p=nullptr;}
 else p=std::malloc(bytes?bytes:1);
 if(!p)throw std::bad_alloc();return p;
}
void release(void*p)noexcept{if(tracking&&p)++deallocations;std::free(p);}
}
void*operator new(std::size_t n){return allocate(n);}void*operator new[](std::size_t n){return allocate(n);}
void operator delete(void*p)noexcept{release(p);}void operator delete[](void*p)noexcept{release(p);}
void operator delete(void*p,std::size_t)noexcept{release(p);}void operator delete[](void*p,std::size_t)noexcept{release(p);}
void*operator new(std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void*operator new[](std::size_t n,std::align_val_t a){return allocate(n,std::size_t(a));}
void operator delete(void*p,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::align_val_t)noexcept{release(p);}
void operator delete(void*p,std::size_t,std::align_val_t)noexcept{release(p);}void operator delete[](void*p,std::size_t,std::align_val_t)noexcept{release(p);}

int main(int argc,char** argv){
 using namespace reloaded::dsp::timefx::late;
 if(argc==3&&std::string(argv[1])=="--profile"){
  auto s=std::make_unique<ReverbObject>();initializeRecoveredReverbProfile(*s);
  auto& a=*reinterpret_cast<LateNetworkAState*>(s->bytes.data()+0xc90);for(auto& r:a.rings)r.samples=nullptr;
  auto& b=*reinterpret_cast<LateNetworkBState*>(s->bytes.data()+0x34230);for(auto& r:b.rings)r.samples=nullptr;
  std::ofstream out(argv[2],std::ios::binary);out.write(reinterpret_cast<const char*>(s->bytes.data()),s->bytes.size());return out?0:1;
 }
 RecoveredReverb effect;ReverbSettings settings;settings.active=true;
 auto snapshot=std::make_unique<ReverbObject>();
 std::array<float,32>left{},right{};bool valid=true;unsigned blocks=0,resets=0,idempotentSnapshots=0;
 tracking=true;
 for(unsigned n=0;n<48;++n){
  settings.mode=n%2;settings.mix=float(n%5)*.25f;settings.decaySeconds=1.0f+float(n%6)*11.8f;
  settings.lowCutHz=20+float(n%5)*120;settings.highCutHz=800+float(n%7)*700;
  settings.predelayMilliseconds=1+float(n%5)*49.75f;
  valid=effect.prepare(48000,settings)&&valid;++resets;
  for(unsigned block=0;block<128;++block){
   left.fill(0);right.fill(0);if(block==0)left[0]=right[0]=.5f;
   effect.processBlock32(left.data(),right.data());++blocks;
   for(unsigned j=0;j<32;++j)valid=std::isfinite(left[j])&&std::isfinite(right[j])&&valid;
   if(block%31==0){settings.active=!settings.active;settings.mix=1.0f-float(block%5)*.25f;valid=effect.setSettings(settings)&&valid;
    std::memcpy(snapshot.get(),&effect.state(),sizeof(ReverbObject));valid=effect.setSettings(settings)&&valid;
    valid=std::memcmp(snapshot.get(),&effect.state(),sizeof(ReverbObject))==0&&valid;++idempotentSnapshots;}
  }
  effect.reset();++resets;valid=effect.resetForSettings(settings)&&valid;++resets;
 }
 tracking=false;
 std::printf("{\"valid\":%s,\"process_blocks\":%u,\"resets\":%u,\"identical_snapshot_checks\":%u,\"new_calls\":%zu,\"delete_calls\":%zu}\n",valid?"true":"false",blocks,resets,idempotentSnapshots,allocations,deallocations);
 return valid&&allocations==0&&deallocations==0?0:1;
}
