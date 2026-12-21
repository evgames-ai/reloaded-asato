#include "../RecoveredTapeDelay.hpp"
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

int main(){
 using namespace reloaded::dsp::timefx::tape;
 RecoveredTapeDelay effect;TapeDelaySettings settings;settings.active=true;
 std::array<float,32>left{},right{};bool valid=true;unsigned blocks=0,resets=0;
 // Include the first use of all coefficient/CRT helpers in the counted region.
 tracking=true;
 for(unsigned n=0;n<48;++n){
  settings.mode=n%4;settings.syncMode=n%3;settings.syncNote=n%21;
  settings.tapeDrive=float(n%5)*.25f;settings.tapeModulation=float((n/5)%5)*.25f;
  settings.treble=float((n/3)%5)*.25f;settings.bass=float((n/7)%5)*.25f;
  valid=effect.prepare(std::array<float,4>{22050,44100,48000,96000}[n%4],settings)&&valid;++resets;
  for(unsigned block=0;block<128;++block){
   left.fill(0);right.fill(0);if(block==0)left[0]=right[0]=.5f;
   effect.processBlock32(left.data(),right.data());++blocks;
   for(unsigned j=0;j<32;++j)valid=std::isfinite(left[j])&&std::isfinite(right[j])&&valid;
   if(block%31==0){settings.width=1.0f-float(block%5)*.25f;valid=effect.setSettings(settings)&&valid;valid=effect.setHostTempo(120.0f+float(block%20))&&valid;}
  }
  effect.reset();++resets;valid=effect.resetForSettings(settings)&&valid;++resets;
 }
 tracking=false;
 std::printf("{\"valid\":%s,\"process_blocks\":%u,\"resets\":%u,\"new_calls\":%zu,\"delete_calls\":%zu}\n",valid?"true":"false",blocks,resets,allocations,deallocations);
 return valid&&allocations==0&&deallocations==0?0:1;
}
