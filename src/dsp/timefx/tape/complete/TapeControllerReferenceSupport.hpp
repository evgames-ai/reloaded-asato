#pragma once
#include "../RecoveredTapeControls.hpp"
#include <cstring>
namespace tape_reference {
using namespace reloaded::dsp::timefx::tape;
template<class F>void parameters(F visit){
 constexpr std::uintptr_t top[]{0x14061b160,0x14061b230,0x14061b260,0x14061b270,0x14061b290,0x14061b2b0,0x14061b2d0,0x14061b310,0x14061b360,0x14061b4b0,0x14061b520,0x14061b5f0,0,0x14061b730};
 for(unsigned j=0;j<14;++j)if(j!=12)visit(j*64,top[j],0);
 constexpr std::uintptr_t mono[]{0x140586cf0,0x140586cb0,0x140586c80,0x140586c50,0x140586c10};
 for(unsigned base:{0xc28u,0xdd0u,0x2400u,0x25a8u})for(unsigned j=0;j<5;++j)visit(base+j*64,mono[j],base);
 constexpr std::uintptr_t stereo[]{0x14058e760,0x14058e720,0x14058e6f0,0x14058e6c0,0x14058e680};
 for(unsigned base:{0x630u,0x818u,0xa00u})for(unsigned j=0;j<5;++j)visit(base+j*64,stereo[j],base);
 visit(0x588,0x1405815d0,0x588);visit(0x5c8,0x140581580,0x588);
 visit(0xbe8,0x14061dac0,0xbe8);visit(0xf78,0x140619280,0xf78);visit(0xfb8,0x1406192b0,0xf78);visit(0xff8,0x1406192e0,0xf78);
 visit(0x1190,0x14061ab40,0x1190);visit(0x11d0,0x14061ab90,0x1190);visit(0x1fb0,0x140618ea0,0x1fb0);
 for(unsigned head=0;head<4;++head){const unsigned base=0x2010+head*0xb8;visit(base+8,0x14060d3a0,base);visit(base+0x48,0x14060d390,base);}
}
inline void callbacks(TapeDelayObject&o,bool bind){
 parameters([&](unsigned offset,std::uintptr_t function,unsigned owner){
  const auto fn=bind?std::uint64_t(function):0ull;const auto self=bind?std::uint64_t(reinterpret_cast<std::uintptr_t>(&o)+owner):0ull;
  auto*b=reinterpret_cast<std::uint8_t*>(&o);std::memcpy(b+offset+0x18,&fn,8);std::memcpy(b+offset+0x20,&self,8);
 });
 for(unsigned m=0;m<4;++m){auto*b=reinterpret_cast<std::uint8_t*>(&o);const int count=4;const auto ptr=bind?std::uint64_t(reinterpret_cast<std::uintptr_t>(b)+0x3b8+m*0x50):0ull;
  std::memcpy(b+0x4f8+m*16,&count,4);std::memcpy(b+0x500+m*16,&ptr,8);}
}
}
